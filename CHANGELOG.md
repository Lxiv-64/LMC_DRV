# Changelog

## 0.4.2 — fix: occasional parasitic stroke with EzCad2 2.14.11 (`MIO_SetSysParam` self-check)

* Fixed: **occasional parasitic stroke** (one extra straight ~60/75 mm line along X or Y, out and
  back to the field edge) while marking with EzCad2 2.14.11 + LMC4 — see
  [`docs/parasitic-stroke.md`](docs/parasitic-stroke.md).
* Cause: `Lmc1.dll` 2.14.11 calls `MIO_SetSysParam` once per process at the first marking start
  (`CLmcDev::Run`) and reads its 64-byte output as a pass/fail self-check result. The 1:1 port of
  the vendor NXP self-check (v0.4.0/v0.4.1) expected status bytes `0x03/0x04/0x06/0x0a/0x09/0x02`,
  but LMC4 answers its NXP channel with header `0x08` on the shim path, so the check looked failed
  in every session. On a failed result Lmc1 silently replaced one coordinate of a later
  `listMarkTo()` record with `10000.0` (clamped to the field limit) and cleared its flag — one
  corrupted list record per session, i.e. the stroke. Continuous repeat marking calls
  `listMarkTo()` very often, so it hit almost always; short single jobs rarely.
* Fix: `MIO_SetSysParam` (`shim/src/api_misc.c`) no longer issues NXP probes; it returns a passing
  result in the same 64-byte layout (`out[0]=0`, `out[1]=idx`, `out[idx]=0`, other bytes
  `(byte)(i+tick)`, return 1). Lmc1 takes the passing branch and the list is not corrupted.
  EzCad2 2.14.11 shows its one-time informational message box at the first marking start of a
  process (press OK); the transport and all other exports are unchanged.
* Verified on LMC4 (`20120331001`) + EzCad2 2.14.11 + WinUSB: continuous/repeat marking on the
  reported document — no stray strokes; list-block traces contain no corrupted record and no
  out-of-field coordinate; `MIO_SetSysParam ... -> genuine (no NXP probe)` once per session.
  `miotest.exe` / `miotest_dll.exe` pass on LMC V2 (EzCad2 2.14.10 path unchanged).
* Binaries: 74 exports; 128 101 B (with firmware), 108 145 B (`-WithoutFirmware`).
* Docs: new `docs/parasitic-stroke.md`; updated `README.md`, `docs/protocol.md`,
  `docs/architecture.md`, `docs/testing.md`, `docs/risks-and-limitations.md`,
  `docs/deployment.md` (sizes), `.gitignore` (drop the obsolete `/_plugins/` rule).

## 0.4.1 — docs: correct EzCad2 version naming, release policy

* Removed the bogus `"Offline"` label from the EzCad2 version name in `CHANGELOG.md`,
  `docs/architecture.md`, `docs/deployment.md`, `docs/deployment.ru.md`,
  `docs/risks-and-limitations.md`: the version is **EzCad2 2.14.11** (2021-02-24); "Offline" was
  only a directory name of one local copy, not a vendor edition.
* `CONTRIBUTING.md`: new section **Releases, tags and versioning** — never delete published
  releases/tags, doc-only fixes become a new patch release, do not use vendor folder names as
  version identifiers, release assets are never re-uploaded under an existing release.
* Binaries unchanged — same DLL assets and SHA256 as v0.4.0.

## 0.4.0 — LMC4 support: 74th export `MIO_SetSysParam`, pipe reset, board↔EzCad pairing

* **LMC4 boards** (`GetVersion` `0x2302`) are now supported: EzCad2 2.14.11 (2021-02-24)
  ships a 40 960-byte, 74-export `LMCMIO.dll` whose `Lmc1.dll` **imports `MIO_SetSysParam` by
  name** — without that export Windows shows a hidden (csrss-owned) "entry point not found" dialog
  and EzCad2 never creates its window. The shim now implements `MIO_SetSysParam` 1:1 from the newer
  vendor `LMCMIO.dll` (randomized `GetTickCount()%0xff` NXP self-check: branches `0x680`/`0x3c90`
  with expected reply codes `4/6/0a/3/9`, branch `jczMod1` (`0x3090`) + `0x3a90` blocks; result
  byte placed at `out[tick & 0x3f]`) and exports `?MIO_SetSysParam@@YAHEPAEI0I@Z` — DLL now has
  **74 exports** (130 909 B with firmware, 111 465 B `-WithoutFirmware`).
* Verified on hardware: LMC4 (`20120331001`) + EzCad2 2.14.11 + shim + WinUSB (LightBurn's driver)
  starts with the normal UI, no "dog" dialog, clean init log (`GetVersion` 0x2302, NXP devnum reply
  header `0x0008` → shim returns 0 → 2.14.11 closes/reopens and continues: Verify, Reset,
  WriteCorTable, laser settings, GetState/ReadPort polling, no non-zero codes); LightBurn keeps
  working on the same driver. `MIO_SetSysParam` is not called during this startup.
* **Board ↔ EzCad2 pairing** documented and enforced by guidance: LMC V2 ↔ EzCad2 2.14.10
  (73-export era), LMC4 ↔ EzCad2 2.14.11 (74-export era). One shim DLL (74 exports) loads under
  both `Lmc1.dll` builds. Running EzCad2 2.14.11 against an LMC V2 board stalls the board's command
  channel (`WinUsb_WritePipe err=121`, ERROR_SEM_TIMEOUT, 1 s per write) until a power cycle — the
  same happens with the newer vendor `LMCMIO.dll`, i.e. a vendor pairing limit, not a shim
  regression; EzCad2 2.14.10 cannot run LMC4 at all ("Can not find dog" even with vendor driver +
  original 36 864 B `LMCMIO.dll`).
* Robustness: pipes are reset with `WinUsb_ResetPipe` on open (before the stale-packet drain);
  write failures in `shim_cmd_raw`/`shim_getstate_raw` are logged with the Win32 error
  (`cmd write FAIL err=…`).
* Docs updated: README (EN/RU), `docs/architecture.md`, `docs/protocol.md` (new `MIO_SetSysParam`
  section), `docs/deployment*.md`, `docs/testing.md` (LMC4 + 2.14.11 procedure), 
  `docs/risks-and-limitations.md` (74-export matrix, pairing risk, timing implications).

## 0.3.4 — documentation: two test boards (fiber + UV controller)

* Corrected the verification scope in `README.md` / `README.ru.md`, `docs/deployment*.md`,
  `docs/testing.md`, `docs/risks-and-limitations.md`: development used **two** LMC V2 boards — a
  UV laser controller (bench debugging, laser source off, no emission) and the main working fiber
  laser (real marking, 35 kHz, 50–1500 mm/s). Earlier text said "one board".
* `docs/risks-and-limitations.md`: new section **Laser source type (fiber / UV / MOPA)** — the
  shim is transport-only, lists the source-related commands it forwards verbatim, what is
  verified (fiber marking; UV-board initialisation) and what is not (UV emission/pulse modes,
  MOPA, other board revisions); notes on disabled EEPROM writes and the loader firmware blob.
* Stale statements fixed: marked `WriteCmdBuf`/`TransferDataZ` as exercised by real marking, and
  replaced the outdated "port firmware upload" TODO.
* Binaries unchanged (same DLL assets and SHA256 as v0.3.3); documentation and release notes only.

## 0.3.3 — GPL-3.0 license, explicit risks section, public release

* License changed from MIT to **GPL-3.0-or-later** (`LICENSE` = canonical GPLv3 text, scope note
  in `NOTICE`: vendor binaries and the generated `firmware_blob.h` are not covered).
* `README.md` / `README.ru.md`: new **Risks and caveats** section (no warranty, unsigned binary,
  narrow one-setup verification, one-program-at-a-time rule, firmware upload interruption,
  EEPROM writes disabled, vendor firmware redistribution caveat, no affiliation).
* `docs/deployment.md`, `docs/deployment.ru.md`, `CONTRIBUTING.md` updated for the new license;
  `extract_fw.ps1` header comment updated.
* Release notes updated with the same risk list. Binary contents unchanged from v0.3.2
  (same sources for the DLL, assets re-attached under v0.3.3).

## 0.3.2 — publishing guide, no-firmware build variant

* `docs/deployment.md` (Russian mirror `docs/deployment.ru.md`, not tracked): GitHub publication
  checklist, release-asset policy and notes template, compatibility matrix, driver-binding /
  cold-start / recovery strategies, build-variant table, legal notes.
* New build switch `-WithoutFirmware` (`-DLMC_WITH_FIRMWARE=0`): compiles `fw_upload()` as a logged
  no-op and does not need `firmware_blob.h`; produces a source-clean DLL without vendor firmware
  chunks (107 033 B vs 126 477 B). `shim\dist\` is not updated by this variant.
* `.gitignore` also excludes `docs/*.ru.md`.

## 0.3.1 — loader upload fix (live-verified), NXP settle retries

* Fix: `open_slot` called `board_init_pipes` (WinUSB pipe policy + drain reads) on the loader
  interface before `fw_upload`; on a pipe-less loader device that made `WinUsb_ControlTransfer`
  fail with `ERROR_NOACCESS (998)` at the first chunk. Loader now uses a bare
  `WinUsb_Initialize` and only `WinUsb_ControlTransfer`, no pipe access.
* Live verified on a board enumerated as `PID_9980`: `fw: uploaded 298 chunks, 3609 bytes` →
  `firmware loaded, device now PID 9899 (idx=0)`; Reset/GetVersion/GetSerialNo/NXP key all OK.
  Device after upload reports serial `20120401`.
* `MIO_NxpGetDevelopNum` retries the request up to 5 times (NXP chip may not answer with the
  `0x12` frame immediately after firmware upload).
* Tools added under `_analysis/shim/tools` (reference): `hubcycle.c` (USB hub port power-cycle via
  `IOCTL_USB_HUB_CYCLE_PORT`), `probe_fw.c` (loader control-transfer diagnostics).

## 0.3.0 — loader firmware upload, deployment docs

* Loader firmware upload implemented in the shim: `fw_upload` sends vendor control OUT transfers
  (`bmRequestType 0x40`, `bRequest 0xA0`, `wValue 0xE600` INIT/FINAL + 298 chunks from
  `shim/src/firmware_blob.h`), then waits for re-enumeration as `PID_9899`.
  Auto-triggered in `open_slot` when the interface path contains `pid_9980`.
* `shim/scripts/extract_fw.ps1` — generate `firmware_blob.h` from vendor `Lmcv2u.sys`
  (chunk table at VA `0x14440`, 298 entries, terminator flag at entry+4).
* Docs: end-to-end deployment procedure (driver bind → build/prebuilt DLL → install → verify →
  revert → troubleshooting) in `README.md` and `README.ru.md`; loader protocol details in
  `docs/protocol.md`, `docs/ioctl-map.md`, `docs/testing.md`, `docs/risks-and-limitations.md`.
* Live status update: real marking (F2) confirmed on LMC V2 (35 kHz, 50–1500 mm/s).

## 0.2.0 — documentation, safety and axis support

* Thread safety: recursive critical section over USB request/reply pairs (all boards, open/close,
  EEPROM/NXP helpers).
* Full port of `MIO_MoveAxisTo` / `MIO_AxisGoOrigin` (polling, window message pump, ESC/SPACE
  cancel `0x8c`, `AxisGoOrigin` timeout `4`, `MIO_Reset` on abort).
* `MIO_GetFlyWaitCount` / `MIO_GetMarkCount`: decode `*out` from the result struct as original.
* Safety: EEPROM-modifying API calls blocked at compile time (`LMC_ALLOW_EEPROM_WRITES=0`,
  opt-in `-AllowEepromWrites`).
* Project packaged for publication: `shim/` tree (src, tools, scripts, dist with SHA256),
  `README.md`, `docs/` (architecture, protocol, ioctl map, risks, testing, reverse engineering),
  `CONTRIBUTING.md`, `LICENSE`.

## 0.1.0 — first working shim

* WinUSB transport replacement for vendor `LMCMIO.dll` (73 exports, x86, MinGW-w64 i686).
* Fixed MSVC struct-return ABI (hidden pointer must be returned in EAX) — root cause of
  "Can not find dog".
* Implemented: main command channel (RUN_COMMAND/GetState/Reset/WriteCmdBuf/TransferDataZ),
  EEPROM/NXP read + NXP write protocol, `NxpGetDevelopNum` (board key signature
  `00 00 00 00 04 93 38 AC`), `EleExecute` (`jczMod1/jczMod2`), `Verify`, `WriteCorTable`,
  `SetFlyRes`, LMCMIO quirks (`SetLaserMode 3|4→1`, `SetTiming` clamp).
* Stale IN packet drain on open + `WriteNxp` echo retries.
* Verified: EzCad2 2.14.10 starts with normal UI on WinUSB driver; LightBurn unaffected.
