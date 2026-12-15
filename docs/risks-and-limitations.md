# Verification matrix, risks and limitations

## What was verified on real hardware (LMC V2 board, `VID_9588&PID_9899`, WinUSB driver)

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
| `GetState`, `Cmd`, `NewCmd`, `Reset`, `WriteCmdBuf`, `TransferDataZ` | OK (WriteCmdBuf/TransferDataZ code-path identical to vendor driver; exercised indirectly by EzCad2 init; real F2 marking not yet tested) |
| `GetVersion`, `GetSerialNo`, `GetListStatus`, `GetPositionXY`, `LaserSignalOff/On`, `ResetList`, `RestartList`, `SetEndOfList`, `StopExecute`, `StopList`, `ReadPort`, `IPG_GetStMO_AP`, `SetControlMode`, `SetDelayMode`, `SetMaxPolyDelay`, `SetFirstPulseKiller`, `SetLaserMode`, `SetTiming`, `SetPwmHalfPeriod`, `SetPwmPulseWidth`, `WritePort`, `WriteAnalogPort1/2/X`, `SetAxisMotionParam`, `SetAxisOriginParam`, `GetAxisPos`, `SetFpkParam`, `SetFpkParam2`, `IPG_OpenMO`, `ENABLEZ`, `SetSPISimmerCurrent`, `SetStandby`, `DisableLaser`, `EnableLaser`, `ExecuteList`, `SetFlyRes`, `SETZDATA` | OK/impl (several exercised during EzCad2 init) |
| `WriteCorTable` | OK (ran 4225 blocks in EzCad2 init) |
| `WriteNxp`, `ReadNxp`, `NxpGetDevelopNum`, `EleExecute` | OK (read/query paths) |
| `Verify` | OK (returns success; vendor driver only compares a constant, no USB) |
| `ReadEpprom`, `ReadAllEpprom`, `EppromGetMark`, `GetLmcPartNo` | OK (read-only) |
| `AxisGoOrigin`, `MoveAxisTo` | axis (full port of original poll/cancel/timeout logic; untested on hardware) |
| `GetFlyWaitCount`, `GetMarkCount` | OK/impl (output `long&` unpacking implemented per decompilation) |
| `WriteEpprom`, `ModifyEpprom`, `EarseEpprom`, `EppromSetMark`, `SetLmcPartNo` | guarded (return 0, no USB traffic unless built with `-AllowEepromWrites`) |
| `EppromSetTimeStamp` | returns 0 (vendor driver has no IOCTL handler for it) |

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

1. **Real marking (F2)**: verified on LMC V2 (35 kHz, 50–1500 mm/s, different power/speed combos);
   unusual parameter combinations were not exhaustively tested.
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
10. **Multi-board**: slot logic mirrors the original (up to 8), but multi-board hardware was not
    available for testing.
11. **`WriteNxp` stays enabled** because the read/query protocol (`NxpGetDevelopNum`,
    `EleExecute`) uses it; only its read-oriented commands were validated on the board.
12. **`GetFlyWaitCount`/`GetMarkCount`**: decoding of `*out` was reconstructed from decompilation
    and never checked against a real marking session.

## Notes for future work

* Port firmware upload (chunk table at driver `0x14440` + `WinUsb_ControlTransfer`) if
  blank-board support under WinUSB is required.
* Validate axis commands with real rotary/axis hardware and record `GetState` busy-bit timing.
* Validate real marking list upload/execution (`WriteCmdBuf` + `ExecuteList`).
* Optional: replace `Sleep()` polling with event-based waits if cancellable blocking reads are
  needed; add opt-in build flag to keep logging on.

