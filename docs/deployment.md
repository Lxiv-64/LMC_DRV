# Publishing and deployment guide

This document answers two questions:

1. **Maintainer:** what exactly goes to GitHub, how, and what must never be committed.
2. **End user:** what to download, in which order to act, and which strategy to pick so that
   LightBurn *and* EzCad2 work on the same board with the same signed WinUSB driver.

Everything below is based on live tests on an LMC V2 board (`USB\VID_9588&PID_9899`, loader
`PID_9980`), Windows 10 x64 (10.0.19045), EzCad2 2.14.10 (2018-01-03, `LMCMIO.dll` 1.0.0.1).

---

## 1. What goes public and what does not

| Kind of file | Tracked in git | Notes |
|---|---|---|
| `shim/src/*.c`, `shim.h`, `LMCMIO.def` | yes | GPL-3.0-or-later, the actual shim |
| `shim/tools/*.c` (tests/probes) | yes | GPL-3.0-or-later |
| `shim/scripts/*.ps1` | yes | build, `extract_fw`, `gendef`, `switch_drv` |
| `docs/*.md`, `README.md`, `CONTRIBUTING.md`, `CHANGELOG.md`, `LICENSE` | yes | |
| `shim/src/firmware_blob.h` | **no** | generated from the vendor `Lmcv2u.sys`; contains vendor firmware chunks |
| `shim/build/`, `shim/dist/` (DLL, exes, `SHA256SUMS.txt`) | **no** | build artefacts; a DLL may be attached to a GitHub *release* instead (section 3) |
| `Ezcad2.14.10(...)/`, `EzCad2Driver/`, `JCZDriverAllInOne/`, `X64AMD_LmcV2u/` | **no** | vendor software/drivers, proprietary |
| `_analysis/` | **no** | Ghidra dumps, sandbox, logs, working notes |
| `README.ru.md`, `docs/*.ru.md` | **no** | private Russian mirrors, excluded by `.gitignore` |

`.gitignore` encodes exactly this. Verify before the first push (section 2, step 1).

---

## 2. GitHub publication checklist (maintainer)

From the repository root (`c:\DPS\LMC_DRV`):

```powershell
git init -b main
git config user.name  "…"          # your name
git config user.email "…"          # your e-mail

git add -A
git status --short --untracked-files=all      # only sources/docs must be listed
```

1. **Check the file list.** Expected roughly:

   ```
   .gitignore  CHANGELOG.md  CONTRIBUTING.md  LICENSE  NOTICE  README.md
   docs/{architecture,deployment,ioctl-map,protocol,reverse-engineering,risks-and-limitations,testing}.md
   shim/scripts/{build,extract_fw,gendef,switch_drv}.ps1
   shim/src/{LMCMIO.def,api_cmd.c,api_misc.c,api_wrap.c,shim.h,shim_cmds.c,shim_usb.c}
   shim/tools/{hubcycle.c,miotest.c,miotest_dll.c,probe.c,probe_fw.c}
   ```

   If any `.dll`, `.exe`, `.sys`, `.inf`, `firmware_blob.h`, `README.ru.md` or vendor folder
   appears — `.gitignore` is not applied (for example because `git init` was run in a parent
   directory). Fix that first; do not commit `-f` anything from the "no" rows.

2. **Sanity check the tracked content** (no binaries, no vendor text):

   ```powershell
   git ls-files | Select-String -Pattern '\.(dll|exe|sys|inf|cat|zip|bin)$'   # must be empty
   git grep -I -n -e "9588" -- ':!docs/*' ':!README.md'                        # IDs only, no blobs
   ```

3. **Build from a clean checkout** to prove that only tracked files are needed:

   ```powershell
   git clone . ..\lmc_clean; cd ..\lmc_clean
   powershell -NoProfile -File shim\scripts\build.ps1 -VendorSys <x86 Lmcv2u.sys>   # or -WithoutFirmware
   ```

4. **Commit, tag, push**:

   ```powershell
   git commit -m "WinUSB LMCMIO.dll shim for BJJCZ LMC v2: initial public release"
   git tag -a v0.3.1 -m "v0.3.1"
   git remote add origin https://github.com/<user>/<repo>.git
   git push -u origin main --tags
   ```

5. **Create the release** (GitHub UI or `gh release create v0.3.1`). Use the template in
   section 3.

6. **Repository settings worth setting once**: description, topics
   (`jcz`, `lmc-v2`, `winusb`, `lightburn`, `ezcad2`, `laser`, `reverse-engineering`),
   Issues enabled, and a note in the description that no vendor binaries are shipped.

---

## 3. Release assets: policy and notes template

**Recommendation: publish sources as the primary deliverable; attach a prebuilt DLL only as a
release asset, never inside the git tree.**

Why not in git: unsigned binary in a source repo, non-reproducible MinGW builds (section 4), and
the with-firmware variant embeds vendor firmware chunks extracted from `Lmcv2u.sys`, which should
not be redistributed inside a GPL-3.0 source repository (see `NOTICE`).

Two build variants can be attached (both verified to compile, 74 exports):

| Asset | Built with | Size (this toolchain) | Behaviour |
|---|---|---|---|
| `LMCMIO.dll` | `build.ps1` (default) | 130 909 B | full cycle: transport + NXP key + **loader firmware upload** (`PID_9980` → `PID_9899`), 74 exports (works under EzCad2 2.14.10 and 2.14.11) |
| `LMCMIO-nofw.dll` | `build.ps1 -WithoutFirmware` | 111 465 B | transport only; a cold-powered board needs one LightBurn start (or the vendor driver) after a power cycle |

Attach `SHA256SUMS.txt` next to the asset. Hashes are **per build**, not stable across rebuilds —
they identify the uploaded file, not the sources. Do not promise "rebuild and compare hashes".

`gh` example:

```powershell
gh release create v0.3.1 --title "v0.3.1 - WinUSB LMCMIO.dll shim" --notes-file RELEASE_NOTES.md `
  shim\dist\LMCMIO.dll shim\dist\SHA256SUMS.txt
```

Release notes template:

```markdown
## What this is
User-mode replacement for the 32-bit `LMCMIO.dll` (EzCad2 JCZ USB transport) that talks to the
LMC V2 board through the stock signed WinUSB driver, so LightBurn and EzCad2 share one driver.

## Verified live
- EzCad2 2.14.10 starts with normal UI on WinUSB; marking works (35 kHz, 50-1500 mm/s, power/speed grid).
- Loader upload: power-cycled board (`PID_9980`) is brought up by EzCad2 alone
  (`fw: uploaded 298 chunks, 3609 bytes` -> `PID_9899`), LightBurn not required.
- NXP key exchange, correction table (65x65), EleExecute configuration reads.

## Assets
- `LMCMIO.dll` - **unsigned**, built from commit `<sha>`; contains vendor firmware chunks for
  the loader upload. Verify `SHA256SUMS.txt`.
- `LMCMIO-nofw.dll` - same code without the firmware blob (`-WithoutFirmware`).
Building from sources is the recommended route - see README "Deployment procedure".

## Not verified yet
Axes/rotary motion on hardware, multiple boards, hotplug, EzCad2 versions other than 2.14.10.

## Not included
No vendor drivers, no EzCad2 files, no `firmware_blob.h` (generated locally from your own
driver package with `shim\scripts\extract_fw.ps1`).
```

---

## 4. Build variants

```powershell
powershell -NoProfile -File shim\scripts\build.ps1                                # default, needs firmware_blob.h
powershell -NoProfile -File shim\scripts\build.ps1 -VendorSys <x86 Lmcv2u.sys>   # generate header + build
powershell -NoProfile -File shim\scripts\build.ps1 -WithoutFirmware                # no vendor firmware data
powershell -NoProfile -File shim\scripts\build.ps1 -AllowEepromWrites              # + EEPROM/NXP write APIs (UNTESTED)
```

* `firmware_blob.h` is generated by `extract_fw.ps1` from the **x86** `Lmcv2u.sys`
  (v5.00.1636.2, `JCZDriverAllInOne`; table located by signature, 298 chunks). The x64 driver
  from `X64AMD_LmcV2u` has a different table — the script says so and refuses.
* `-WithoutFirmware` skips the header and compiles `fw_upload()` as a logged no-op
  (`-DLMC_WITH_FIRMWARE=0`). The artefact lands in `shim\build\`, `shim\dist\` is not touched.
* `-AllowEepromWrites` is a separate, **not hardware-tested** switch; keep it out of default builds.
* MinGW-w64 builds are **not bit-reproducible** (PE timestamps); the same sources give a
  different SHA256 on every build. Functional check is the export table (74 symbols) plus
  `miotest` / `miotest_dll`.
* Toolchain: MinGW-w64 **i686** (32-bit) gcc (`winget install MSYS2.MSYS2`,
  `C:\msys64\usr\bin\pacman -S mingw-w64-i686-gcc`). No MSVC, no WDK, no kernel driver.

---

## 5. Compatibility

| Item | Supported / verified | Notes |
|---|---|---|
| OS | Windows 10 x64 (tested, 10.0.19045) | Windows 11 expected but not tested; 32-bit Windows not tested |
| EzCad2 | **LMC V2 → 2.14.10** (2018-01-03); **LMC4 → 2.14.11 Offline** (2021-02-24, `EzCad2.exe` 2 859 008, `Lmc1.dll` 655 360) | export table must match the matching `LMCMIO.dll` (73 exports for 2.14.10 / 74 for 2.14.11); the shim exports 74 and loads under both. **Never run 2.14.11 with an LMC V2 board** — the board's command channel stalls (`WinUsb_WritePipe err=121`) until a power cycle |
| `LMCMIO.dll` (original) | 2.14.10: 1.0.0.1, x86, MFC42u, 36 864 B, 73 exports; 2.14.11: 40 960 B, 74 exports (+`MIO_SetSysParam`) | another build → run `gendef.ps1`, diff, rebuild |
| Device driver | WinUSB (`winusb.inf` / `ezcad2.inf`, service `WINUSB`), interface GUID `{76650bf0-545c-4b30-b652-f62991fc89e9}` | this is LightBurn's driver; no vendor KMDF driver is used |
| Board | LMC V2 (`GetVersion` `0x2301`) and LMC4 (`GetVersion` `0x2302`), `VID_9588` `PID_9899` (working), `PID_9980` (loader) | three boards were used: two LMC V2 (UV controller for bench debugging with the source off — serial `20120401`; and the working fiber laser with real marking) and one LMC4 (`20120331001`, EzCad2 2.14.11 — normal UI + init verified). Other LMC revisions untested |
| Laser source | fiber (real marking, 35 kHz, 50–1500 mm/s) and UV controller (initialisation only, no emission) | MOPA not tested; actual UV lasing/pulse parameters not exercised. The shim is transport-only and does not interpret the source type |
| LightBurn | uses the same WinUSB interface | unmodified; do not run simultaneously with EzCad2 |
| Architecture | shim is **x86** (EzCad2 is 32-bit) | the driver is x64 WinUSB - the normal WOW64 + WinUSB combination |

Not supported / not tested: EzCad2 2.14.10 on LMC4 (fails with "Can not find dog" even with the
vendor driver + original `LMCMIO.dll`), EzCad2 2.14.11 on LMC V2 (stalls the board — see above),
multiple boards connected at once, hubs with power switching, EzCad2 in demo mode, vendor
`Lmcv2u.sys` + shim at the same time (pointless — the vendor driver already registers the vendor
interface GUID).

---

## 6. Operating conditions and strategies

### 6.1 Driver binding strategy

**Target state: WinUSB bound to the board, permanently.** LightBurn then works natively and
EzCad2 works through the shim; nothing has to be switched or replugged.

* Bind once per PC: `EzCad2Driver\dpinst-x64.exe`, or one LightBurn start, or Device Manager →
  Update driver → `EzCad2Driver\ezcad2.inf`.
* Check: `(Get-PnpDeviceProperty -InstanceId 'USB\VID_9588&PID_9899\...' -KeyName DEVPKEY_Device_Service).Data`
  must be `WINUSB`.
* Keep the vendor driver package installed but **unbound**: it is the recovery path (6.3).

### 6.2 Cold-start (loader `PID_9980`) strategy

After a power cycle a clean board enumerates as `PID_9980` with no pipes; something must upload
the firmware before `PID_9899` appears.

| Strategy | How | When to use |
|---|---|---|
| **S1 — shim uploads firmware** | default shim: `MIO_Open` detects `pid_9980`, does `WinUsb_ControlTransfer` INIT → 298 chunks → FINAL, waits ≤20 s for `PID_9899` | normal case, verified live |
| S2 — LightBurn once | start LightBurn, let it report that it is programming the controller, close it, start EzCad2 | if S1 fails (e.g. `-WithoutFirmware` build, power dip during upload) |
| S3 — vendor driver | `shim\scripts\switch_drv.ps1 -which vendor`, start EzCad2, then `-which winusb` | last resort; needs re-binding afterwards |

Do not cut power during an upload; if it happened, repeat S1 (a failed upload leaves the board in
loader state, it is not damaged).

### 6.3 Recovery matrix

| Symptom | Meaning | Action |
|---|---|---|
| EzCad2: "Can not find dog! Soft will work at demo state" | board not opened, or NXP key exchange failed | check `LMC_SHIM_LOG`: `open_slot ... FAIL` / `nxp` lines; usually wrong driver or board still in loader |
| log: `CreateFileW failed err=5` | another process holds the board | close LightBurn / other EzCad2 copy; retry |
| log: `loader PID 9980 detected` … `fw: chunk N failed` | firmware upload problem | power-cycle and retry; fall back to S2 |
| log: `open_slot ... FAIL err=` (other) | not WinUSB-bound, or device missing | check service = `WINUSB`, re-bind driver |
| marking starts but nothing happens | EzCad2 parameters, or device held by another program | verify with `miotest.exe` (board must be free) |
| need to return to stock | — | restore `LMCMIO.orig.dll` (optionally `-which vendor`) |

### 6.4 Version-lock strategy

The shim replaces a binary by name and export list. Therefore:

* keep the original as `LMCMIO.orig.dll` next to the shim (revert = one rename);
* pin the EzCad2 version (2.14.10); after any EzCad2 upgrade re-run `shim\scripts\gendef.ps1` on
  the new `LMCMIO.dll` and diff against `shim\src\LMCMIO.def`; if names/ordinals changed, the
  shim must be rebuilt before use;
* never mix versions: an upgraded EzCad2 with an old shim can call a missing export and abort.

### 6.5 Exclusivity

One USB interface, one open handle. LightBurn and EzCad2 must not run at the same time; the second
one fails with access denied (`err=5`) or sees mismatched replies. Sequential use needs no replug
and no driver change — that is the whole point of the project.

### 6.6 What not to touch

EEPROM/NXP **writing** APIs are compiled out (`LMC_ALLOW_EEPROM_WRITES=0`). They are not needed for
normal operation (marking, axes, firmware upload) and carry a real risk of corrupting calibration
data. Firmware upload is unrelated to EEPROM: it uses vendor control transfers only.

---

## 7. End-user pre-flight (5 minutes)

```powershell
# 1. driver bound to WinUSB?
(Get-PnpDeviceProperty -InstanceId 'USB\VID_9588&PID_9899\20120401' -KeyName DEVPKEY_Device_Service).Data

# 2. transport works (board free, EzCad2/LightBurn closed)
& shim\build\miotest.exe

# 3. ABI/exports work
Push-Location shim\build; .\miotest_dll.exe; Pop-Location

# 4. EzCad2 with the shim
$env:LMC_SHIM_LOG = "C:\temp\ezcad.log"; .\EzCad2.exe
```

Expected in the log: `open_slot(0) OK` → `NxpGetDevelopNum ... 00 00 00 00 04 93 38 ac` →
normal (non-demo) EzCad2 window. Then run a small marking job.

---

## 8. Legal and redistribution notes

* Shim sources and docs are GPL-3.0-or-later (`LICENSE`, scope note in `NOTICE`); vendor drivers,
  EzCad2 and the extracted firmware blob are proprietary and **not** covered.
* Publishing the source tree must not include `firmware_blob.h`, vendor `.sys`/`.inf`/`.cat`,
  or EzCad2 files. A release-asset DLL built with the firmware blob contains vendor firmware
  chunks: attach it with an explicit note, or ship only the `-WithoutFirmware` variant.
* This is an independent interoperability project; no vendor code is linked at build time except
  the generated firmware table.


