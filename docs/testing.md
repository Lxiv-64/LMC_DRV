# Testing

## Prerequisites

* Board bound to the WinUSB driver (LightBurn `ezcad2.inf`), service `WINUSB`
  (`Get-PnpDevice -PresentOnly | ? InstanceId -match '9588'`).
* No other process using the board (close LightBurn/EzCad2).
* Built artefacts from `shim\scripts\build.ps1` (`shim\build\*.exe`, `shim\dist\LMCMIO.dll`).

## Test boards

Three boards were used during development (one at a time; all enumerate as `VID_9588&PID_9899`
with the same WinUSB interface GUID):

| Board | Role | Used for |
|---|---|---|
| LMC V2 — UV laser controller (`0x2301`) | bench debugging, **laser source off** | transport bring-up, `miotest` / `miotest_dll`, EzCad2 2.14.10 startup sequence |
| LMC V2 — main fiber laser (`0x2301`) | working machine | real marking: 35 kHz, 50–1500 mm/s, power/speed sweep |
| LMC4 (`0x2302`, serial `20120331001`) | `GetVersion` 0x2302, EzCad2 **2.14.11** | startup/init with the shim; verify 74-export DLL loads; functional check with LightBurn on the same WinUSB driver |

The logs do not record which serial belongs to which LMC V2 board (serial `20120401` was observed
after the loader firmware upload). No emission was fired on the UV board; no MOPA board was
available.

**Board ↔ EzCad2 pairing:** LMC V2 works with EzCad2 2.14.10 only; LMC4 works with EzCad2 2.14.11
only. Do not run 2.14.11 with an LMC V2 board — its newer NXP probing stalls the V2 command channel
(`WinUsb_WritePipe err=121`, every write times out for 1 s) until the board is power-cycled.

## 1. `miotest.exe` — transport smoke test

Links the shim sources directly and prints live results. Safe: run/read commands only (no EEPROM
or NXP writes, no motion). Expected output on a working LMC V2 board:

```
ifguid=76650bf0-545c-4b30-b652-f62991fc89e9
open=1 count=1 lasterr=...
GetState               rc=0 code=0x0000 v1=0x0220 v2=0x0000
Reset                  rc=0 code=0x0000 v1=0x2301 v2=0x0001
GetVersion             rc=0 code=0x0000 v1=0x2301 v2=0x0001
GetSerialNo            rc=0 code=0x0000 v1=0x0007 v2=0x000e
Verify                 rc=0 code=0x0000 v1=0x0000 v2=0x0000
Cmd(0x25 ReadPort)     rc=0 code=0x0000 v1=0x0032 v2=0x0000
ReadEpprom rc=1 ... (0x40 bytes, last byte 0x00)
GetMark rc=1 ...
GetLmcPartNo rc=1 ...
ReadNxp rc=1 ... (0x40 bytes)
NxpGetDevelopNum rc=1: 00 00 00 00 04 93 38 ac  (expect 00 00 00 00 04 93 38 ac)
EleExecute('jczMod2') rc=1 len=18 data: ...
GetState2              rc=0 code=0x0000 v1=0x0220 v2=0x0000
SetLaserMode(0..4) ...
```

`v1` values are board/version specific; the NXP develop number signature and `EleExecute rc=1`
are the key indicators that the board "key" verification path works.

## 2. `miotest_dll.exe` — ABI / export test

Loads `LMCMIO.dll` with `LoadLibrary`, resolves MSVC-decorated names
(`?MIO_GetState@@YA?AUtagResult@@E@Z` etc.) and checks that every `tagResult`-returning function
returns the hidden pointer in EAX (`EAX == &st` in output). Run it from the directory that
contains `LMCMIO.dll` (or copy the DLL next to the exe). This catches the most dangerous ABI class
of bugs.

## 3. EzCad2 sandbox run

Never test against the only copy of the vendor directory. Keep a sandbox copy with the shim:

1. copy the whole EzCad2 folder to a scratch directory;
2. back up `LMCMIO.dll` (e.g. `LMCMIO.orig.dll`) and put `shim\dist\LMCMIO.dll` in its place;
3. set `LMC_SHIM_LOG=<sandbox>\shim.log` (optional) and start `EzCad2.exe`;
4. expected: normal UI, title `2.14.10 - No title`, no "Can not find dog" dialog; in the log:
   `MIO_Open flag=0` → `open_slot(0) OK` → `MIO_GetLmcInfo map=1,...` → `MIO_GetSerialNo` →
   `GetVersion (cmd 0007)` → `MIO_IPG_GetStMO_AP` → `NxpGetDevelopNum` (write+nxp devnum
   `00 00 00 00 04 93 38 ac`) → many `MIO_EleExecute jczMod1/jczMod2` → `WriteCorTable` (`cmd 0010`
   ×4225) → `EnableLaser/SetControlMode/SetLaserMode` → periodic `MIO_GetState`;

5. if the run is killed instead of exiting normally, the device may keep one reply in EP 0x81;
   the shim drains pipes on the next open (watch for `drained N stale packets on open` in log).

## 3b. LMC4 + EzCad2 2.14.11

Same sandbox procedure with the 2.14.11 folder (`EzCad2.exe` 2 859 008, `Lmc1.dll` 655 360,
`LMCMIO.dll` 40 960) and the same 74-export `LMCMIO.dll`. Expected:

* process starts, main window `EzCad2.14.11 - No title`, no system "entry point not found" dialog,
  no "Can not find dog" dialog;
* log: `MIO_Open OK` → `GetLmcInfo` → `GetSerialNo` → `GetVersion (cmd 0007)` → `v1=0x2302` →
  `MIO_IPG_GetStMO_AP` → `MIO_NxpGetDevelopNum` (board reply header `0x0008`, shim returns 0;
  5 attempts) → `MIO_Close()` → `MIO_Open` again → `MIO_Verify`, `MIO_Reset`, `MIO_WriteCorTable`,
  laser settings → periodic `MIO_GetState` / `MIO_ReadPort`; no non-zero result codes;
* `MIO_SetSysParam` (74th export) is not called during startup; it is called once per process at
  the first marking start (`CLmcDev::Run`) — the shim answers with a passing result without NXP
  probes (`MIO_SetSysParam ... -> genuine (no NXP probe)` in the log) and EzCad2 shows its
  one-time informational message box (press OK).

If an "entry point not found" dialog is suspected, note that this system dialog is owned by
`csrss`, so `Process.MainWindowTitle` of the EzCad process is empty — enumerate top-level windows
of all processes by title to find it (it names the missing `MIO_*` export).

## 3c. Parasitic stroke regression (EzCad2 2.14.11 + LMC4, fixed in v0.4.2)

The occasional extra straight stroke on 2.14.11 (see `docs/parasitic-stroke.md`) is a one-record
coordinate corruption produced by `Lmc1.dll` after a failed `MIO_SetSysParam` self-check. Regression
check with the v0.4.2+ shim:

1. start EzCad2 2.14.11 with a document that is repeated many times (the original report used a
   multi-copy pattern and **continuous / infinite repeat marking** — the defect is much more
   likely there); at the first marking start EzCad2 shows its one-time informational message box
   (press OK); the shim log must contain
   `MIO_SetSysParam b=0 n1=15 outlen=64 -> genuine (no NXP probe)` — exactly once per session;
2. let the repeat run for several passes. Expected: no stray straight stroke to the field edge
   and back, parameters/trace of the marking unchanged;
3. if logging/tracing is enabled, check the list blocks: there must be no record with
   `w5=0001`/`len=ffff` (a clamped 0x1FFFF length) and no out-of-field mark-to coordinate;
4. the same shim DLL must still start EzCad2 2.14.10 with an LMC V2 board (no such check there).

## 4. Logging

All USB activity is logged only when `LMC_SHIM_LOG` is set (path to file). Log lines:
`MIO_*` calls, `cmd b=.. blk=..`, `cmd resp=..`, `nxp/nxpw` replies, `ele` results, drain events.
Keep logging off for normal use (minor overhead).

## 5. Manual checks on the real machine

* EzCad2: open a simple document, mark a tiny job at low power (or pen mode) — validates
  `WriteCmdBuf`/`ExecuteList`; check that axis/rotary functions work if hardware is present.
* LightBurn: unchanged WinUSB path; verify it still connects after using EzCad2 (close EzCad2
  first).
* Driver binding check: `shim\scripts\switch_drv.ps1 -which vendor` restores the vendor driver
  (for loader/firmware work), `-which winusb` switches back for LightBurn + shim.

## 6. Loader firmware upload test (power cycle)

The board uploads firmware into RAM on every power-up (enumerates first as `PID_9980`). To verify
the shim's own upload path (`fw_upload`):

1. bind the board to WinUSB (as above), close LightBurn/EzCad2, set `LMC_SHIM_LOG`;
2. power-cycle the board (or replug USB) and confirm enumeration as `9980`:
   `Get-PnpDevice -PresentOnly | ? InstanceId -match '9588'` → name "JCZ USB Loader"/PID_9980;
3. start EzCad2 with the shim. Expected log:
   `open_slot(0): loader PID 9980 detected, uploading firmware` →
   `fw: uploaded 298 chunks, 3609 bytes` →
   `open_slot(0): firmware loaded, device now PID 9899 (idx=0)` →
   normal init (`NxpGetDevelopNum 00 00 00 00 04 93 38 ac`, …);
4. the device stays `PID_9899` until the next power cycle; LightBurn is not involved.
Firmware chunks come from `shim/src/firmware_blob.h` (regenerate with
`shim/scripts/extract_fw.ps1` from the vendor `Lmcv2u.sys`).

