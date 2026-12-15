# Changelog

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
