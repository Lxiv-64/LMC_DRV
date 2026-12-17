# Verification matrix, risks and limitations

## What was verified on real hardware (LMC V2 and LMC4 boards, `VID_9588&PID_9899`, WinUSB driver)

Boards used during development (all enumerate as `VID_9588&PID_9899`, same WinUSB interface
GUID):

* **LMC V2 boards** (`GetVersion` `0x2301`, EzCad2 2.14.10):
  * **UV laser controller** — used for bench debugging with the laser source switched off (no
    emission). Transport, `miotest`/`miotest_dll` and the EzCad2 startup sequence were worked out
    on it.
  * **Main working fiber laser** — the machine used for real marking (35 kHz, 50–1500 mm/s,
    different power/speed combinations).
* **LMC4 board** (`GetVersion` `0x2302`, serial `20120331001`, EzCad2 2.14.11 2021-02-24):
  startup sequence verified — normal UI, no "dog" dialog, no non-zero result codes; the board
  answers `GetVersion` `0x2302`, NXP devnum header `0x0008` (shim's `NxpGetDevelopNum` returns 0),
  then 2.14.11 closes/re-opens and continues (`MIO_Verify`, `Reset`, `WriteCorTable`, ...).
  EzCad2 2.14.10 on this board fails ("Can not find dog") even with the vendor driver and the
  original 36 864-byte `LMCMIO.dll` — the older software does not know LMC4.

The logs do not itemise which check ran on which of the two LMC V2 boards; serial `20120401` was
observed after the loader firmware upload. Actual UV lasing (short pulses, high PRF, burst
modes) was not exercised. Functional marking on LMC4 was confirmed by the maintainer
(EzCad2 2.14.11 + shim + WinUSB, LightBurn on the same driver).

* EzCad2 2.14.10 startup: `Open` → `GetLmcInfo` → `GetSerialNo` → `GetVersion` → `IPG_GetStMO_AP`
  → `NxpGetDevelopNum` → NXP `EleExecute` reads (`jczMod1`, `jczMod2`, many blocks) →
  `WriteCorTable` (65×65 = 4225 cmd `0x10` blocks, all `code=0`) → `EnableLaser`,
  `SetControlMode`, `SetLaserMode`, `SetTiming` → idle `GetState` polling.
  Result: normal UI, **no demo dialog** (screenshot captured during testing).
* `miotest.exe`: `GetState`, `Reset`, `GetVersion`, `GetSerialNo`, `Verify`, `Cmd(0x25 ReadPort)`,
  `ReadEpprom`, `EppromGetMark`, `GetLmcPartNo`, `ReadNxp`, `NxpGetDevelopNum`
  (returns `00 00 00 00 04 93 38 AC`), `EleExecute("jczMod2", {0x10,0x00})`.
* `miotest_dll.exe`: all called through `LoadLibrary` + MSVC-decorated names; verifies that
  `tagResult`-returning functions return the hidden pointer in EAX.

## Export status (74 exports)

Legend: **OK** = implemented and exercised on hardware; **OK/impl** = implemented from
decompilation, thin wrapper, not individually exercised; **axis** = implemented full port,
not exercised on hardware (no axis attached); **guarded** = implemented but blocked by default
(`LMC_ALLOW_EEPROM_WRITES=0`).

| Export(s) | Status |
|---|---|
| `GetClassGUID`, `Open`, `OpenNewDev`, `Close(int)`, `Close()`, `GetDevHandle`, `GetLmcInfo` | OK |
| `GetState`, `Cmd`, `NewCmd`, `Reset`, `WriteCmdBuf`, `TransferDataZ` | OK (WriteCmdBuf/TransferDataZ code-path identical to vendor driver; exercised by EzCad2 init and by real marking on the fiber machine, 35 kHz / 50–1500 mm/s) |
| `GetVersion`, `GetSerialNo`, `GetListStatus`, `GetPositionXY`, `LaserSignalOff/On`, `ResetList`, `RestartList`, `SetEndOfList`, `StopExecute`, `StopList`, `ReadPort`, `IPG_GetStMO_AP`, `SetControlMode`, `SetDelayMode`, `SetMaxPolyDelay`, `SetFirstPulseKiller`, `SetLaserMode`, `SetTiming`, `SetPwmHalfPeriod`, `SetPwmPulseWidth`, `WritePort`, `WriteAnalogPort1/2/X`, `SetAxisMotionParam`, `SetAxisOriginParam`, `GetAxisPos`, `SetFpkParam`, `SetFpkParam2`, `IPG_OpenMO`, `ENABLEZ`, `SetSPISimmerCurrent`, `SetStandby`, `DisableLaser`, `EnableLaser`, `ExecuteList`, `SetFlyRes`, `SETZDATA` | OK/impl (several exercised during EzCad2 init) |
| `WriteCorTable` | OK (ran 4225 blocks in EzCad2 init) |
| `WriteNxp`, `ReadNxp`, `NxpGetDevelopNum`, `EleExecute` | OK (read/query paths) |
| `Verify` | OK (returns success; vendor driver only compares a constant, no USB) |
| `ReadEpprom`, `ReadAllEpprom`, `EppromGetMark`, `GetLmcPartNo` | OK (read-only) |
| `AxisGoOrigin`, `MoveAxisTo` | axis (full port of original poll/cancel/timeout logic; untested on hardware) |
| `GetFlyWaitCount`, `GetMarkCount` | OK/impl (output `long&` unpacking implemented per decompilation) |
| `WriteEpprom`, `ModifyEpprom`, `EarseEpprom`, `EppromSetMark`, `SetLmcPartNo` | guarded (return 0, no USB traffic unless built with `-AllowEepromWrites`) |
| `EppromSetTimeStamp` | returns 0 (vendor driver has no IOCTL handler for it) |
| `SetSysParam` (74th export, added in the 2.14.11-era `LMCMIO.dll` 40 960 B) | OK — returns a **passing** self-check result in the vendor 64-byte layout (`out[0]=0`, `out[1]=idx`, `out[idx]=0`, other bytes `(byte)(i+tick)`, return 1), no NXP probes. Required for `Lmc1.dll` 2.14.11 to load the DLL; called once per process from `CLmcDev::Run()` (first marking start). The former 1:1 NXP self-check failed on LMC4 (`0x08` replies vs expected status codes) and made 2.14.11 corrupt one coordinate in a later list record — the parasitic stroke of v0.4.0/v0.4.1, fixed in v0.4.2 (`docs/parasitic-stroke.md`) |

## Laser source type (fiber / UV / MOPA)

The shim is a transport adapter: it does not read, decode or gate any laser-source parameter.
Everything the software does for a particular source travels as ordinary command blocks:
`IPG_GetStMO_AP` (0x34), `IPG_OpenMO` (0x33), `SetFpkParam` (0x62), `SetFpkParam2` (0x2e),
`SetFirstPulseKiller` (0x1a), `SetSPISimmerCurrent` (0x3c), `ENABLEZ` (0x39/0x3a),
`SetPwmPulseWidth` (6), `SetPwmHalfPeriod` (0x1e), `WriteAnalogPort1/2/X` (0x22–0x24),
`SetLaserMode` (0x1b), `SetTiming` (0x1c), `SetStandby` (0x1d), `SetControlMode` (0x16),
`SetDelayMode`/`SetMaxPolyDelay` (0x17/0x18), `SetFlyRes`, `SETZDATA` (0x3b). They are all
implemented as transparent wrappers (the only processing is the two quirks copied from the
vendor `LMCMIO.dll`: `SetLaserMode(3|4)→1` and the `SetTiming` clamp).

Verified:
* fiber source: real marking works (35 kHz, 50–1500 mm/s, several power/speed combinations);
* UV controller board: same enumeration (`VID_9588&PID_9899`), same WinUSB GUID, same startup
  sequence (NXP key check, `EleExecute`, `WriteCorTable`, `GetState` polling) — bench debugging
  was done on it with the source off.

Not verified:
* actual UV emission: short pulses, high PRF, burst/high-speed modes were never fired;
* MOPA sources — no MOPA board was available; the transport is source-agnostic, but this has not
  been demonstrated on hardware;
* other board revisions (different LMC revision, different endpoint set or loader PID) — see
  risks 2, 10 below.

Notes for MOPA/UV users:
* the EEPROM/NXP write APIs are disabled by default; if the application needs to store
  calibration/part data in EEPROM, it will see the write fail (`[blocked]` in the log);
* the loader firmware blob comes from the vendor x86 `Lmcv2u.sys`; it looks like USB-controller
  (8051) code, i.e. interface-level, not source-level, but on another board revision it has not
  been verified. Use `-WithoutFirmware` if in doubt.

## Changes made for safety / robustness after the first working prototype

* **Thread safety**: recursive `CRITICAL_SECTION` around every USB request/reply pair
  (equivalent to vendor `Mio_MutexDevio`). Without it concurrent `MIO_*` calls from different
  EzCad2 threads could interleave reads and corrupt replies.
* **Axis support**: `MoveAxisTo`/`AxisGoOrigin` are now full ports: command block, `GetState`
  polling (`v1 & 0x0040` busy bit), `PeekMessage` pump on the passed window, ESC/SPACE cancel
  (`code=0x8c` + `MIO_Reset`), `AxisGoOrigin` timeout in seconds (`code=4` + `MIO_Reset`).
* **EEPROM/NXP modifying APIs are blocked by default** (`LMC_ALLOW_EEPROM_WRITES 0` in
  `shim.h`): `WriteEpprom`, `ModifyEpprom`, `EarseEpprom`, `EppromSetMark`, `SetLmcPartNo`
  return 0 without touching the board. Reason: payload formats were reconstructed from
  decompilation and these commands never appeared on the wire in our tests; a wrong write can
  corrupt calibration/keys stored in EEPROM. Enable only with a backup and accepted risk.
* **Stale IN packets**: on open, EP `0x81`/`0x88` are drained with short-timeout reads;
  `WriteNxp` retries up to 10 times to skip leftovers. Without this, a forcefully killed EzCad2
  left a reply in the device FIFO and the next process failed the NXP key check
  ("Can not find dog").

## Known risks / limitations

1. **Real marking (F2)**: verified on the working fiber LMC V2 machine (35 kHz, 50–1500 mm/s,
   different power/speed combos); unusual parameter combinations were not exhaustively tested.
   On the UV controller board nothing was emitted — the source was off during bench debugging, so
   UV lasing itself is unverified.
2. **Firmware loader (PID 9980)**: implemented in the shim (`fw_upload`, chunk table in
   `firmware_blob.h`, 298 chunks, control transfers `0x40/0xA0`). Verified live on a board in
   loader state: `uploaded 298 chunks, 3609 bytes`, device re-enumerated as `PID 9899` (serial
   `20120401`), NXP key check and commands OK afterwards. Note: after upload the NXP chip may need
   a moment to settle — `MIO_NxpGetDevelopNum` now retries up to 5 times. Recovery fallback:
   LightBurn once or vendor driver (`switch_drv.ps1 -which vendor`).
3. **Exclusive use**: LightBurn and EzCad2 must not open the board simultaneously (one USB
   interface, shared pipes). The WinUSB interface is exclusive: while one process holds it, the
   second `CreateFile` fails with `ERROR_ACCESS_DENIED` (err=5). Sequential use works.
4. **Timing**: reads are synchronous with 1000 ms WinUSB timeout (vendor driver had async WDF
   timeouts 50/100/150 ms). On a dead/hung board a single read may block up to ~1 s, and
   `WriteNxp` retries up to 10 reads — if the board stops answering that call can stall the UI for
   ~10 s. Ordinary commands have no cancel, axis polling has message-pump cancel. Observed in
   practice: an LMC V2 board fed with EzCad2 2.14.11 returned `WinUsb_WritePipe err=121`
   (ERROR_SEM_TIMEOUT, 1 s per write) until power-cycled — this matches the "severe UI lags".
5. **Authorization gate removed**: vendor driver refused `TRANS_COMMAND` until `EnableHardware`
   verified the key; the shim does not enforce it (the board does not require it).
6. **Hotplug**: `Lmc1` registers device notifications on the WinUSB GUID we return; re-plugging
   the board while EzCad2 is running was not tested.
7. **Version coupling / board pairing**: two vendor generations are known —
   * EzCad2 **2.14.10** (2018-01-03), `LMCMIO.dll` 36 864 B, 73 exports, `Lmc1.dll` imports 59 →
     **LMC V2** (`GetVersion` `0x2301`);
   * EzCad2 **2.14.11** (2021-02-24, `EzCad2.exe` 2 859 008, `Lmc1.dll` 655 360),
     `LMCMIO.dll` 40 960 B, 74 exports (+`MIO_SetSysParam`), `Lmc1.dll` imports 57 → **LMC4**
     (`GetVersion` `0x2302`).
   The shim exports 74 names, so one DLL loads under both `Lmc1.dll` builds. **Do not run EzCad2
   2.14.11 with an LMC V2 board**: its newer NXP start-up communication makes the V2 firmware stop
   accepting commands on EP `0x02` (`WinUsb_WritePipe err=121`) until the board is power-cycled
   (observed with the v0.4.0/v0.4.1 shim and with the newer vendor `LMCMIO.dll`), so it is a
   vendor pairing limit. And EzCad2 2.14.10 cannot run an LMC4 board at all ("Can not find dog"
   even with vendor driver + original LMCMIO 36 864 B). Any other EzCad2/LMCMIO version may have
   different exports or semantics — regenerate `LMCMIO.def` and re-verify.
8. **Unsigned DLL**: Windows SmartScreen/antivirus may flag a freshly built `LMCMIO.dll`.
9. **Demo/simulation mode** (`MIO_Open(nonzero)`) returns minimal canned values — enough to keep
   the UI alive, not a full replica of the vendor simulator.
10. **Multi-board**: slot logic mirrors the original (up to 8). Two boards (UV controller and
    fiber machine) were used one at a time; opening two boards simultaneously was not tested.
11. **`WriteNxp` stays enabled** because the read/query protocol (`NxpGetDevelopNum`,
    `EleExecute`) uses it; only its read-oriented commands were validated on the board.
12. **`GetFlyWaitCount`/`GetMarkCount`**: decoding of `*out` was reconstructed from decompilation
    and never checked against a real marking session.

## Notes for future work

* Record which serial / instance id belongs to which of the two LMC V2 test boards (fiber vs UV);
  loader firmware upload was seen on `20120401`.
* Test real UV emission (short pulses / high PRF / burst) and, if hardware appears, a MOPA source.
* `MIO_SetSysParam`: confirmed invoked by EzCad2 2.14.11 once per process at the first marking
  start (`CLmcDev::Run`); v0.4.2 returns a passing result without NXP probes (the NXP self-check
  failed on LMC4 and caused the parasitic stroke — `docs/parasitic-stroke.md`).
* Validate axis commands with real rotary/axis hardware and record `GetState` busy-bit timing.
* Validate real marking list upload/execution (`WriteCmdBuf` + `ExecuteList`).
* Optional: replace `Sleep()` polling with event-based waits if cancellable blocking reads are
  needed; add opt-in build flag to keep logging on.

