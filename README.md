# LMC_DRV — WinUSB transport shim for BJJCZ LMC laser controllers (LMC V2 / LMC4)

A user-mode replacement of the vendor `LMCMIO.dll` (JCZ SDK USB transport, 32-bit) that talks to
LMC boards (`USB\VID_9588&PID_9899`, loader `PID_9980`: LMC V2 and LMC4) through **WinUSB**. Goal:
**LightBurn** and **EzCad2** work with the same device driver, without reinstalling drivers or
replugging the board. No kernel driver is written or modified: the board keeps the stock signed
WinUSB driver (from LightBurn's `ezcad2.inf`), and EzCad2 loads this `LMCMIO.dll` instead of the
vendor one.

## Status

* EzCad2 2.14.10 starts with the normal (non-demo) UI on the WinUSB driver; **real marking works**
  (verified on an LMC V2 fiber machine: typical 35 kHz, 50–1500 mm/s, different power/speed
  combinations). A second LMC V2 board — a UV laser controller — was used for bench debugging with
  the laser source switched off (transport, `miotest`, EzCad2 startup; no emission). MOPA is
  untested.
* **LMC4 boards** (`GetVersion` `0x2302`) are supported through **EzCad2 2.14.11**, whose
  `Lmc1.dll` imports the extra export `MIO_SetSysParam` (added in the 40 960-byte vendor
  `LMCMIO.dll`). The shim implements it, so the same DLL (74 exports) loads under both
  `2.14.10` and `2.14.11`. Verified on an LMC4 board: EzCad2 2.14.11 + shim + WinUSB starts with
  the normal UI and LightBurn keeps working on the same driver.
* **Board ↔ EzCad2 pairing matters** — use EzCad2 **2.14.10** with LMC V2 and EzCad2 **2.14.11**
  with LMC4. Do **not** run EzCad2 2.14.11 against an LMC V2 board: its newer NXP start-up
  communication leaves the V2 firmware not accepting command writes (EP `0x02` timeouts,
  `WinUsb_WritePipe err=121`) until the board is power-cycled — the same happens regardless of
  which `LMCMIO.dll` is used, this is a vendor pairing limit, not a shim bug.
* **Fixed in v0.4.2:** occasional single parasitic stroke (straight ~60/75 mm line out and back to
  the field edge) with EzCad2 **2.14.11** — `MIO_SetSysParam` now returns a passing self-check
  result without NXP probes; see `docs/parasitic-stroke.md`.
* Transport, NXP key exchange, correction-table upload, `EleExecute` configuration reads and axis
  waiting loops (`MoveAxisTo`/`AxisGoOrigin`) are ported from the vendor code.
* **Loader firmware upload (`PID_9980` → `PID_9899`) is implemented** in the shim: a power-cycled
  board is brought up by EzCad2 itself, LightBurn is not required. Verified live in loader state:
  `fw: uploaded 298 chunks, 3609 bytes` → device re-enumerated as `PID_9899` (serial `20120401`)
  and normal operation/NXP key check worked.
* EEPROM/NXP **writing** APIs stay blocked at compile time for safety (`LMC_ALLOW_EEPROM_WRITES=0`,
  opt-in with `-AllowEepromWrites`); this is separate from firmware upload.

## Risks and caveats (read before use)

* **No warranty, use at your own risk.** This is an independent reverse-engineering project. The
  shim replaces a vendor DLL and drives a laser controller; a bug can cause wrong motion or wrong
  laser output. Check the marking area, start with low power on a safe test pattern, and keep the
  machine/laser interlocks working — the shim does not change any safety circuitry, and you are
  responsible for safe operation. GPL-3.0 provides no warranty (see `LICENSE`).
* **Unsigned binary.** The DLL is not code-signed; SmartScreen/antivirus may warn or block it.
* **Narrow verification.** Confirmed on Windows 10 x64 (19045) with the WinUSB driver from
  LightBurn on three boards: two LMC V2 (`0x2301`, EzCad2 2.14.10 — a fiber machine with real
  marking and a UV controller used for bench debugging with the source off) and one LMC4
  (`0x2302`, EzCad2 2.14.11 — startup/init verified, functional check by the maintainer). NOT
  verified on hardware: UV/MOPA lasing itself, axes/rotary motion, two boards at once, hotplug,
  other EzCad2 versions, Windows 11. Full matrix: `docs/risks-and-limitations.md`.
* **Version pairing (LMC V2 ↔ EzCad2 2.14.10, LMC4 ↔ EzCad2 2.14.11).** Using EzCad2 2.14.11
  with an LMC V2 board hangs the board's command channel until a power cycle (EP `0x02` write
  timeouts, `err=121`); this happens with the newer vendor `LMCMIO.dll` as well, so it is a vendor
  pairing limit, not a shim regression. Keep both EzCad2 builds side by side if you have both
  board generations.
* **One program at a time.** LightBurn and EzCad2 share one USB interface and its pipes; the
  WinUSB interface is exclusive — while one program holds the board, the second one cannot open it
  (`ERROR_ACCESS_DENIED`, `err=5`).
* **Firmware upload after a power cycle.** The default build writes vendor firmware into the
  board (control transfers, `PID_9980` → `PID_9899`). Do not cut power while the log says
  `uploading firmware`: an interrupted upload leaves the board in loader state. It is recoverable
  (power-cycle and retry, or start LightBurn once, or use the vendor driver).
* **EEPROM/NXP write APIs are disabled** (`LMC_ALLOW_EEPROM_WRITES=0`) because a wrong write may
  corrupt calibration data; do not enable them without an EEPROM backup. Firmware upload does not
  touch EEPROM.
* **Vendor firmware data is not free.** The default `LMCMIO.dll` embeds firmware chunks extracted
  from the vendor `Lmcv2u.sys`; that data is not covered by GPL-3.0 and its redistribution may be
  restricted where you live. The `-WithoutFirmware` build avoids it.
* This project is not affiliated with or endorsed by BJJCZ or LightBurn; their software and
  trademarks remain theirs.

## Why there is a problem at all

* Both software packages target the same USB IDs: LightBurn's INF (`EzCad2Driver\ezcad2.inf`)
  binds `VID_9588&PID_9980/9899` to `winusb.inf`; the vendor package (`X64AMD_LmcV2u\Lmcv2u.inf`,
  also the same driver as x86 `JCZDriverAllInOne`) binds the same IDs to `Lmcv2u.sys`
  (KMDF 1.9, v5.00.1636.2).
* A USB device node can have exactly one function driver in Windows. Switching between WinUSB and
  the vendor KMDF driver means driver replacement + device re-enumeration (and usually a replug).
* Note: the x86 `Lmcv2u.sys` from `JCZDriverAllInOne` cannot load on 64-bit Windows at all; the
  build that actually runs on Win10 x64 is `X64AMD_LmcV2u\Lmcv2u.sys` (same protocol, x64).

## Key idea: replace the user-mode transport, keep WinUSB in the kernel

```
EzCad2.exe ──► Lmc1.dll (JCZ SDK, CLmcDev) ──► LMCMIO.dll ──► WinUSB ──► LMC V2 board
               ▲ (also direct: CLmcDev::EleExecute)   (this project)
LightBurn.exe ──────────────────────────────────────► WinUSB ──► LMC V2 board
```

1. All hardware access of EzCad2 is isolated in one module: `LMCMIO.dll` (vendor: x86, MFC42u,
   v1.0.0.1; 36 KB / 73 exported `MIO_*` functions in EzCad2 2.14.10; 40 960 B / 74 exports —
   adds `MIO_SetSysParam` — in EzCad2 2.14.11). `Lmc1.dll` (SDK) imports 59 (2.14.10) or 57
   (2.14.11) of them; `EzCad2.exe` never touches the driver directly.
2. `LMCMIO.dll` is only a thin adapter: it finds the device via SetupAPI + `CreateFileW`, then
   calls `DeviceIoControl` with 17 vendor IOCTL codes. The vendor driver in turn just translates
   those into USB interrupt transfers (12-byte command block → EP `0x02`, 8-byte reply ← EP `0x88`,
   EEPROM/NXP on EP `0x01`/`0x81`, 0xC00-byte transfer, etc.).
3. Hence the driver can stay WinUSB (LightBurn works natively), and the same USB sequences can be
   produced in user mode by our `LMCMIO.dll`, which is exactly what this project does.

## How the shim works

* **Drop-in DLL**: exports 74 MSVC-decorated `__cdecl` symbols (`shim/src/LMCMIO.def`) — the 73
  from `LMCMIO.dll` 1.0.0.1 plus `?MIO_SetSysParam@@YAHEPAEI0I@Z` added in the 2.14.11-era
  `LMCMIO.dll` — same calling convention and same `struct tagResult` (6 bytes) ABI, see "ABI"
  below. Extra exports are harmless for `Lmc1.dll` 2.14.10, missing ones are fatal for 2.14.11
  (the loader shows a hidden "entry point not found" dialog owned by `csrss`).
* **Device discovery**: `MIO_GetClassGUID` returns the WinUSB interface GUID
  `{76650bf0-545c-4b30-b652-f62991fc89e9}` (published by LightBurn's INF via `DeviceInterfaceGUIDs`)
  instead of the vendor GUID `{8BC4C1E1-1DC9-11D9-A23C-000B6A23DC28}`. As a result, `Lmc1.dll`'s
  own `SetupDi*` enumeration and `RegisterDeviceNotificationW` work against the WinUSB interface
  with **no INF/registry edits**. Our own open path uses the same GUID, `SetupDiEnumDeviceInterfaces`
  + `CreateFileW(..., FILE_FLAG_OVERLAPPED)` + `WinUsb_Initialize` (Win10 requires OVERLAPPED on
  the handle), then `WinUsb_WritePipe`/`WinUsb_ReadPipe` on the device endpoints.
* **Protocol reimplemented 1:1** from the vendor decompilation (client `LMCMIO.dll` for block
  contents and quirks, driver `Lmcv2u.sys` for USB mapping):
  * `RUN_COMMAND`: block `{cmd,p1..p5}` (12 bytes) → EP `0x02`, reply 8 bytes ← EP `0x88`
    (first 6 bytes are the `tagResult`; commands `0x10`/`0x3b` have no reply);
  * `GetState` (fixed cmd `7`, reply `{code=0, v1=reply[6..7], v2=0}`) and `Reset` (= cmd `3`);
  * list transfer (`WriteCmdBuf`: 0xC00 bytes + cmd `0x19` loop + reply loop), `TransferDataZ`;
  * EEPROM read `{07 00 01 00}` / write `{07 00 00 00 <payload10>}`; NXP read `{09 00 00 00}`,
    NXP write (0x42-byte request + echo check), `NxpGetDevelopNum`, `EleExecute`
    (`jczMod1`/`jczMod2` select strings + `0x3a90` data blocks);
  * `MIO_SetSysParam` (2.14.11 export): `Lmc1.dll` 2.14.11 calls it once per process at the first
    marking start (`CLmcDev::Run`) and reads the 64-byte output as a pass/fail self-check result.
    The shim fills it with a passing result (`out[0]=0`, `out[1]=idx`, `out[idx]=0`, other bytes
    `(byte)(i+tick)`, return 1) and issues **no NXP probes** — the vendor NXP self-check expected
    status codes that LMC4 does not return on our NXP path, and a failed result made 2.14.11
    corrupt one list coordinate (the parasitic stroke of v0.4.0/v0.4.1, `docs/parasitic-stroke.md`);
  * axis motion: `MoveAxisTo`/`AxisGoOrigin` with `GetState` busy polling (`v1 & 0x40`),
    window message pump, ESC/SPACE cancel (`0x8c`), timeout (`4`);
  * LMCMIO quirks that the board expects: `SetLaserMode(3|4)` is sent as `1`,
    `SetTiming` clamps `0→1`, `>255→255`.
* **The "dog" is the board itself** (no dongle/licence file is needed with correct drivers):
  during startup `Lmc1` reads the NXP develop number (`MIO_NxpGetDevelopNum`) and compares it with
  `00 00 00 00 04 93 38 AC`; the shim reproduces the board exchange byte-for-byte, which is why
  EzCad2 shows the normal UI instead of "Can not find dog! Soft will work at demo state".
* **Robustness**: recursive `CRITICAL_SECTION` serializes USB request/reply pairs (like the vendor
  `Mio_MutexDevio`); on open the pipes are reset (`WinUsb_ResetPipe`) and the IN endpoints
  `0x81`/`0x88` are drained with short-timeout reads (the board keeps an unread reply in its FIFO
  across process restarts); `WriteNxp` retries reading until the echo matches; write failures are
  logged with their Win32 error (`cmd write FAIL err=…`).
* **Safety gates**: EEPROM-modifying APIs (`WriteEpprom`, `ModifyEpprom`, `EarseEpprom`,
  `EppromSetMark`, `SetLmcPartNo`) are compiled out by default (`LMC_ALLOW_EEPROM_WRITES=0`);
  logging is off unless `LMC_SHIM_LOG` is set.

### ABI notes (the most important part for maintainers)

* All exports are `__cdecl`.
* `struct tagResult` is 6 bytes (`uint16 code, v1, v2`). MSVC returns such structs via a hidden
  pointer passed as the **first** argument, and the callee **must return that pointer in EAX**
  (callers dereference `EAX`). In C: `tagResult* __cdecl shim_MIO_X(tagResult* ret, ...) { ...; return ret; }`.
  `struct _GUID` (16 bytes, `MIO_GetClassGUID`) follows the same rule.
  This was the root cause of the first "Can not find dog" failure: with `void` functions `Lmc1`
  read garbage as the result code.

## What a normal EzCad2 start looks like over the shim

With `LMC_SHIM_LOG` enabled the log shows (abridged, live capture on LMC V2):

```
MIO_Open flag=0            -> open_slot(0) OK          (SetupDi + CreateFileW + WinUsb_Initialize)
MIO_GetLmcInfo             -> map=1,0,0,0,0,0,0,0      (board present in slot 0)
MIO_GetSerialNo            -> cmd 0009, code=0 v1=0007 (card index used by lmc_GetValidDev, must be 0..7)
GetVersion                 -> cmd 0007 0001, v1=0x2301
MIO_IPG_GetStMO_AP         -> cmd 0034, v1=0x41
MIO_NxpGetDevelopNum       -> WriteNxp 0x42-byte req + ReadNxp -> 00 00 00 00 04 93 38 ac  (board "dog" key)
MIO_EleExecute jczMod2/1   -> NXP select string + 0x3a90 data blocks (configuration reads)
MIO_WriteCorTable          -> cmd 0015, then 65*65 cmd 0010 blocks (4225 commands, all code=0)
MIO_EnableLaser / SetControlMode / SetLaserMode (3 -> sent as 1) / ...
MIO_GetState (polling)     -> cmd 0007, v1=0x0220
```

If the board is not found or the key check fails, EzCad2 falls back to demo mode
(`MIO_Open flag=1`, simulation). The same sequence, with `GET_LMC_INFO` etc., is documented in
`docs/protocol.md`.

**LMC4 + EzCad2 2.14.11** (dated 2021) differs slightly: `GetVersion` returns `0x2302`, the NXP
develop-number reply uses header `0x0008` instead of `0x0012` (so the shim's `MIO_NxpGetDevelopNum`
returns 0), and after that failed probe 2.14.11 closes and re-opens the board and continues with the
normal initialization (`MIO_Verify`, `Reset`, `WriteCorTable`, laser parameters, `GetState`/`ReadPort`
polling) — no "dog" dialog, no error codes in the log, full UI. `MIO_SetSysParam` is needed at
load time (import) and is called once per process at the first marking start; the shim answers
with a passing result without NXP probes (EzCad2 then shows its one-time informational message box
— press OK).

## What stays untouched

* The Windows driver binding and driver binaries (WinUSB INF `oem44.inf`, vendor INFs, CAT files,
  signatures) — nothing in the kernel is patched or added.
* `EzCad2.exe`, `Lmc1.dll`, `DataMgr.dll`, marking/UI/licence code.
* LightBurn itself and its WinUSB usage.
* Only `LMCMIO.dll` in the EzCad2 directory is replaced (back up the original). No files under
  `Program Files`, no registry edits.

## Requirements and constraints

1. The board must be bound to the WinUSB driver (service `WINUSB`), i.e. LightBurn's INF.
   Driver binding can be switched with `shim\scripts\switch_drv.ps1 -which winusb|vendor`.
2. EzCad2 version must match the board: **LMC V2 → EzCad2 2.14.10** (`LMCMIO.dll` 1.0.0.1, 73
   exports, `GetVersion` `0x2301`), **LMC4 → EzCad2 2.14.11** (`LMCMIO.dll` 40960 B / 74 exports,
   `GetVersion` `0x2302`). The shim DLL (74 exports) works for both. Never run 2.14.11 against an
   LMC V2 board (the board stops accepting commands until a power cycle). For any other version run
   `shim\scripts\gendef.ps1` and review the exports.
3. Do not run LightBurn and EzCad2 simultaneously — one USB interface, shared pipes. Sequential use
   is fine.
4. Power-cycled board enumerates as loader `PID_9980`; the shim uploads firmware automatically on
   first open (waits up to ~20 s while the device re-enumerates as `PID_9899`). Verified live on
   the loader (`uploaded 298 chunks, 3609 bytes`). Fallback for rare failures: start LightBurn once
   or switch to vendor driver (`switch_drv.ps1 -which vendor`).
5. Not tested yet on hardware: axes/rotary motion, multi-board, hotplug; full power-cycle →
   EzCad2-only startup is covered by the loader test in `docs/testing.md`.
   Real marking (F2) works on LMC V2 (verified: typical 35 kHz, 50–1500 mm/s, several power/speed
   combos). See `docs/risks-and-limitations.md` for the full matrix and risks.

## Deployment procedure (from scratch, for an end user)

The full guide — GitHub publication checklist, release-asset policy, compatibility matrix and the
driver-binding / cold-start / recovery strategies — is in `docs/deployment.md`.

What you need: Windows 10/11 x64, an EzCad2 folder matching your board (LMC V2 → 2.14.10, LMC4 →
2.14.11), the board itself, and either the prebuilt `shim/dist/LMCMIO.dll` or MSYS2/MinGW-w64 i686
to build it.

1. **Bind the board to WinUSB** (once per PC):
   * easiest: run `EzCad2Driver\dpinst-x64.exe` (LightBurn's DPInst), or simply install/run
     LightBurn once (it installs its `ezcad2.inf`), or
   * Device Manager → find the board (unknown device with VID_9588 / "Laser Mark Control Board
     V2 [USB]") → Update driver → Browse my computer → point to `EzCad2Driver` (contains
     `ezcad2.inf`).
   Verify: Device Manager shows the device without warnings; service must be `WINUSB`:
   `(Get-PnpDeviceProperty -InstanceId 'USB\VID_9588&PID_9899\...' -KeyName DEVPKEY_Device_Service).Data`
   (if you prefer scripting: `powershell -File shim\scripts\switch_drv.ps1 -which winusb`, requires DevCon).
2. **Get `LMCMIO.dll`** — build from sources (recommended; reproducible from the tracked files):
   ```powershell
   # install 32-bit toolchain (once): winget install MSYS2.MSYS2
   #   then: C:\msys64\usr\bin\pacman -S mingw-w64-i686-gcc
   powershell -NoProfile -File shim\scripts\build.ps1 -VendorSys <path\to\x86\Lmcv2u.sys>
   # result: shim\build\LMCMIO.dll (and shim\dist refreshed); optional checks:
   & shim\build\miotest.exe                     # board free, driver = WinUSB
   Push-Location shim\build; .\miotest_dll.exe; Pop-Location
   ```
   `firmware_blob.h` is generated locally from the vendor x86 `Lmcv2u.sys` (from the EzCad2
   driver package) and is intentionally not stored in the repository. If a prebuilt DLL is
   published as a separate release asset, verify its SHA256 before use.
3. **Install into EzCad2**: close EzCad2; in the EzCad2 folder rename the stock `LMCMIO.dll` to
   `LMCMIO.orig.dll`, then copy `shim\dist\LMCMIO.dll` there (no registry edits, no files outside
   the EzCad2 folder).
4. **First run**: optional `set LMC_SHIM_LOG=C:\temp\ezcad.log` then start `EzCad2.exe`.
   Expected: normal UI, no "Can not find dog!" dialog. If the board was power-cycled, the log shows
   `loader PID 9980 detected, uploading firmware` → `firmware loaded, device now PID 9899`;
   otherwise `open_slot(0) OK` and `NxpGetDevelopNum 00 00 00 00 04 93 38 ac`.
5. **Use**: LightBurn (WinUSB) and EzCad2 (shim) — one at a time, close the other first.
6. **Revert**: restore `LMCMIO.orig.dll`; optionally `switch_drv.ps1 -which vendor` or Device
   Manager → Update driver → vendor `X64AMD_LmcV2u\Lmcv2u.inf`.
7. **Troubleshooting** (with log enabled): `open_slot ... FAIL` → driver not WinUSB or device busy
   (`err=5`/access denied means another program holds the board); "Can not find dog"/demo →
   NXP key exchange failed, check log for `nxp` lines; stuck after "loader PID 9980" → retry, or
   start LightBurn once to restore firmware.


## Repository layout

| Path | Contents |
|---|---|
| `shim/src/` | `shim.h`, `shim_usb.c` (WinUSB I/O, locking, ResetPipe+drain, loader firmware upload), `shim_cmds.c` (wire commands), `api_cmd.c` / `api_wrap.c` / `api_misc.c` (74 exports incl. `MIO_SetSysParam`), `LMCMIO.def`; `firmware_blob.h` is generated locally (`extract_fw.ps1`) and not tracked |
| `shim/tools/` | `miotest.c` (direct-link smoke test), `miotest_dll.c` (LoadLibrary + decorated names + EAX ABI check), `probe.c` (WinUSB enumeration diagnostics) |
| `shim/scripts/` | `build.ps1` (MinGW-w64 i686), `gendef.ps1` (regenerate export table), `extract_fw.ps1` (regenerate `firmware_blob.h` from vendor driver), `switch_drv.ps1` (DevCon binding switch) |
| `shim/build/`, `shim/dist/` | Local build outputs (DLL/exes, SHA256); ignored by git, attach a built DLL only as a separate release asset if desired |
| `docs/` | `architecture.md`, `protocol.md`, `ioctl-map.md`, `risks-and-limitations.md`, `testing.md`, `reverse-engineering.md` |
| `_analysis/` | Working evidence: Ghidra decompilations (`Lmcv2u.decomp.txt`, `LMCMIO.decomp.txt`), strings, scripts, `NOTES.md`, EzCad2 sandbox; vendor driver packages and the EzCad2 copy used for analysis live under `_analysis/vendor/` |
| `_analysis/vendor/` | Vendor binaries kept locally for analysis (`EzCad2Driver/`, `X64AMD_LmcV2u/`, x86 `JCZDriverAllInOne/Lmcv2u.sys`) — proprietary, exclude from publication |

## Build

MinGW-w64 **i686** gcc (32-bit), e.g. `C:\msys64\mingw32\bin\gcc.exe`; no MSVC needed.

```powershell
powershell -NoProfile -File shim\scripts\build.ps1    # -> shim\build\*.exe + LMCMIO.dll, refreshes shim\dist
# first build needs vendor x86 Lmcv2u.sys to generate firmware_blob.h (auto-detected in vendor dirs
# if present, otherwise pass -VendorSys <path>):
powershell -NoProfile -File shim\scripts\build.ps1 -VendorSys C:\path\to\Lmcv2u.sys
powershell -NoProfile -File shim\scripts\build.ps1 -WithoutFirmware    # no vendor firmware blob (loader upload disabled)
powershell -NoProfile -File shim\scripts\build.ps1 -AllowEepromWrites  # opt-in EEPROM write APIs (untested!)
```

Build variants and what each artefact contains: `docs/deployment.md` section 4.

## Tests

```powershell
& shim\build\miotest.exe                                   # transport smoke test (read-only)
Push-Location shim\build; .\miotest_dll.exe; Pop-Location  # export/ABI test (EAX == &st)
```

Expected outputs and live verification notes: `docs/testing.md`.

## Documentation map

* `docs/deployment.md` — GitHub publication checklist, release assets policy, compatibility
  matrix, cold-start/driver-binding strategies, recovery matrix, build variants.
* `docs/architecture.md` — component boundaries, ABI, GUIDs, shim state.
* `docs/protocol.md` — endpoints, command block format, all wire sequences (RUN_COMMAND, list
  transfer, EEPROM, NXP/`EleExecute`, axis, timings, error codes).
* `docs/ioctl-map.md` — vendor driver IOCTL table, constants, loader/firmware notes.
* `docs/risks-and-limitations.md` — per-export verification matrix, safety gates, risks, TODO.
* `docs/reverse-engineering.md` — how the protocol was recovered, tooling, evidence locations.
* `CONTRIBUTING.md` — workflow, coding/ABI rules, PR checklist.

## License

GPL-3.0-or-later — see `LICENSE` and the scope note in `NOTICE`. Vendor binaries kept in this
working directory (`_analysis/vendor/`: `X64AMD_LmcV2u`, `JCZDriverAllInOne`, `EzCad2Driver`, EzCad2
files) are proprietary and not covered; do not redistribute them. `shim/src/firmware_blob.h` contains firmware chunks
extracted from the vendor `Lmcv2u.sys` — treat it like the vendor binary (regenerate locally with
`shim/scripts/extract_fw.ps1`, or build with `-WithoutFirmware`).

