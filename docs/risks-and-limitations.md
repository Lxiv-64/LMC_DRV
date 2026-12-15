# Verification matrix, risks and limitations

## What was verified on real hardware (two LMC V2 boards, `VID_9588&PID_9899`, WinUSB driver)

Boards used during development (both enumerate as `VID_9588&PID_9899`, same WinUSB interface
GUID, same initialisation sequence):

* **UV laser controller** — used for bench debugging with the laser source switched off (no
  emission). Transport, `miotest`/`miotest_dll` and the EzCad2 startup sequence were worked out
  on it.
* **Main working fiber laser** — the machine used for real marking (35 kHz, 50–1500 mm/s,
  different power/speed combinations).

The logs do not itemise which check ran on which of the two boards; serial `20120401` was
observed after the loader firmware upload. Actual UV lasing (short pulses, high PRF, burst
modes) was not exercised.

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

## Export status (73 exports)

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
   interface, shared pipes). Sequential use works.
4. **Timing**: reads are synchronous with 1000 ms WinUSB timeout (vendor driver had async WDF
   timeouts 50/100/150 ms). On a dead/hung board a call may block up to ~1 s; ordinary commands
   have no cancel, axis polling has message-pump cancel.
5. **Authorization gate removed**: vendor driver refused `TRANS_COMMAND` until `EnableHardware`
   verified the key; the shim does not enforce it (the board does not require it).
6. **Hotplug**: `Lmc1` registers device notifications on the WinUSB GUID we return; re-plugging
   the board while EzCad2 is running was not tested.
7. **Version coupling**: exports/behavior were recovered for `LMCMIO.dll 1.0.0.1` shipped with
   EzCad2 2.14.10 (2018-01-03). Another EzCad2/LMCMIO version may have different exports or
   semantics — regenerate `LMCMIO.def` and re-verify.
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

* Record which serial / instance id belongs to which of the two test boards (fiber vs UV), and
  validate the loader firmware upload on the other board revision.
* Test real UV emission (short pulses / high PRF / burst) and, if hardware appears, a MOPA source.
* Validate axis commands with real rotary/axis hardware and record `GetState` busy-bit timing.
* Validate real marking list upload/execution (`WriteCmdBuf` + `ExecuteList`).
* Optional: replace `Sleep()` polling with event-based waits if cancellable blocking reads are
  needed; add opt-in build flag to keep logging on.

