# Contributing

## License of contributions

The project is released under GPL-3.0-or-later (`LICENSE`; scope note in `NOTICE`). By submitting
a pull request you agree that your contribution is licensed under the same terms. Do not paste
vendor binaries, vendor firmware data or decompiled vendor code into tracked files.

## Ground rules

1. **Do not modify the vendor binaries** kept under `_analysis/vendor/` (`X64AMD_LmcV2u/`,
   `EzCad2Driver/`, `JCZDriverAllInOne/`, EzCad2 copies). Work on copies (`_analysis/...` sandbox).
2. **Never experiment with EEPROM/NXP write paths on a board you cannot restore.** They are
   blocked by default (`LMC_ALLOW_EEPROM_WRITES=0` in `shim/src/shim.h`). Keep them blocked unless a
   change is explicitly about them and tested against a backed-up board.
3. Changes must keep the DLL a drop-in replacement: same 74 decorated exports, `__cdecl`,
   `tagResult` returned via hidden pointer returned in EAX, 32-bit x86.
4. Keep the USB request/reply pairs inside `shim_lock()`/`shim_unlock()` (recursive critical
   section). `CRITICAL_SECTION` is re-entrant, so nesting is fine.
5. Keep logging behind `LMC_SHIM_LOG` (no file/side effects by default).

## Development workflow

```powershell
# build DLL + tools into shim\build and refresh shim\dist
powershell -NoProfile -File shim\scripts\build.ps1
# smoke test on the board (driver must be WinUSB)
& shim\build\miotest.exe
# ABI test (run from a directory containing LMCMIO.dll)
Copy-Item shim\dist\LMCMIO.dll shim\build -Force
Push-Location shim\build; .\miotest_dll.exe; Pop-Location
```

For protocol work: enable logging (`LMC_SHIM_LOG`) and compare against the vendor behaviour. The
reference decompilation is in `_analysis/` (`LMCMIO.decomp.txt` for client-side call semantics,
`Lmcv2u.decomp.txt` for driver-side USB semantics, `docs/ioctl-map.md` for the summary).

## Adding / fixing an export

1. Check prototype in `_analysis/ezcad/out/LMCMIO.info.txt` (demangled) and mapping in
   `shim/src/LMCMIO.def` (mangled). `tagResult`-returning functions must return `ret`.
2. Implement in `api_cmd.c` (core/open/identity), `api_wrap.c` (simple command wrappers) or
   `api_misc.c` (EEPROM/NXP/verify/axis/misc). Use `shim_wrap_cmd(r, board, cmd, ...)` for plain
   `RUN_COMMAND` wrappers. Port any special-casing (clamping, pre-checks) from
   `LMCMIO.decomp.txt` — see `SetLaserMode`, `SetTiming`, `SETZDATA` for examples.
3. If the wrapper has output parameters (e.g. `GetFlyWaitCount`), unpack them exactly as the
   original did; note LMCMIO reads `uint` pairs from the 6-byte result.
4. Rebuild, run `miotest_dll.exe` (ABI), then test live with `miotest.exe` or the EzCad2 sandbox.

## Regenerating `LMCMIO.def` for another LMCMIO version

```powershell
powershell -NoProfile -File shim\scripts\gendef.ps1 -Dll <path\to\LMCMIO.dll> -Out shim\src\LMCMIO.def
```
The script runs `objdump -p` on the DLL, extracts `?MIO_*` names and emits
`<mangled> = shim_MIO_<Short>` lines (with `?MIO_Close@@YAXXZ` mapped to `shim_MIO_CloseNone`).
Review the diff carefully: new/removed names need matching C stubs in `api_*.c`.

## Testing checklist before a PR

- [ ] `shim\scripts\build.ps1` builds without warnings/errors (both off and with `-AllowEepromWrites`
      if touching guarded code).
- [ ] `miotest_dll.exe` shows `EAX == &st` for all called functions.
- [ ] `miotest.exe` passes on real board (`NxpGetDevelopNum` signature OK).
- [ ] EzCad2 sandbox starts with normal UI (no demo dialog); log shows expected init sequence.
- [ ] `docs/risks-and-limitations.md` status matrix updated for anything newly tested or changed.
- [ ] No vendor binaries or personal paths added to `shim/`, `docs/`.

## Repository hygiene

* `_analysis/` is the working evidence area (decompilations, scripts, sandbox). It is fine to
  reference it from docs, but do not make the shim build depend on it.
* Exclude vendor binaries before publishing the repository (they are proprietary).
* `.gitignore` enforces this: tracked content is only `README.md`, `README.ru.md` (ignored —
  private), `LICENSE`, `NOTICE`, `CONTRIBUTING.md`, `CHANGELOG.md`, `docs/*.md`, `shim/src/*.c|*.h|*.def`,
  `shim/tools/*.c`, `shim/scripts/*.ps1` and `.gitignore`. Ignored: `_analysis/`, vendor dirs and
  any `*.exe/*.dll/*.sys/*.cat/*.inf/*.pdb/*.bin/*.zip/*.log`, `shim/build/`, `shim/dist/`, and
  `shim/src/firmware_blob.h` (generated from vendor firmware).
* Quick check before publishing: `git status --short --ignored` must show only the tracked file set
  above; `firmware_blob.h`, `LMCMIO.dll` and all vendor folders must be listed as ignored.

## Releases, tags and versioning

* Version numbers follow `0.x.y`: new feature/compatibility work bumps `x`, documentation or
  packaging corrections bump `y`.
* **Never delete a published release or tag.** Each version gets its own tag (`vX.Y.Z`) and its own
  GitHub release; older releases stay available even if superseded. Do not force-move or re-point
  an existing tag.
* A documentation-only fix is released as a new patch version (e.g. v0.4.1) that states in the notes
  that the binaries are identical to the previous release (with the same SHA256).
* Do not reuse the folder name of a vendor distribution as a version identifier: EzCad2 versions are
  `2.14.10`, `2.14.11`, …; directory names like `… Offline` are local labels only.
* Release assets are built once per release (`LMCMIO.dll`, `LMCMIO-nofw.dll`, `SHA256SUMS.txt`) and
  are never re-uploaded under an existing release.
