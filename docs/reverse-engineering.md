# Reverse-engineering notes

## Artifacts analysed

| File | Role |
|---|---|
| `Ezcad2.14.10(20180103)\EzCad2.exe` | MFC GUI app; imports `CLmcDev::*` from Lmc1, `gf_GetSoftFunCode` etc. from DataMgr |
| `...\Lmc1.dll` | JCZ SDK layer (`CLmcDev`), imports 59 `MIO_*` from LMCMIO and dog/licence getters from DataMgr; registers device notifications |
| `...\LMCMIO.dll` | USB transport layer (v1.0.0.1, x86, MFC42u, 36 KB) — replaced by the shim |
| `...\DataMgr.dll` | license parameters (`gf_GetDog*`, `gf_GetSoftFunCode`) — not related to the USB protocol |
| `JCZDriverAllInOne\Lmcv2u.sys` | vendor KMDF driver 5.00.1636.2 **x86** (cannot load on x64 Windows; source of protocol reference) |
| `X64AMD_LmcV2u\Lmcv2u.sys` | vendor KMDF driver 5.00.1636.2 **x64** (the build that actually works on Win10 x64; logically identical) |
| `EzCad2Driver\ezcad2.inf` + `dpinst-x64.exe` | LightBurn WinUSB INF; sets `DeviceInterfaceGUIDs={76650bf0-545c-4b30-b652-f62991fc89e9}` |

Evidence kept in `_analysis/`:

* `_analysis/jcz/out/Lmcv2u.decomp.txt` — full Ghidra decompilation of vendor driver (x86 build)
  plus `Lmcv2u.func_strings.txt`, `Lmcv2u.strings.txt`, Ghidra project `_analysis/jcz/ghidra_proj`.
* `_analysis/ezcad/out/LMCMIO.decomp.txt` — full Ghidra decompilation of vendor `LMCMIO.dll`;
  `LMCMIO.info.txt` (exports/imports with demangled prototypes), `Lmc1.info.txt`,
  `lmc1.dis.txt` (full objdump for cross-referencing IAT calls), `ioctlmap.txt`.
* `_analysis/drv64/` — Reserved for the x64 driver analysis (same protocol as x86).
* `_analysis/shim/NOTES.md` — chronological work log.
* `_analysis/ezcad/sandbox/` — EzCad2 copy with the shim + `screen.png` proof of normal UI.

## Tooling used

diec 4.0.0 (identification), rizin 0.9.1 (`rz-bin -qs/-zy/-E`, byte searches), Ghidra 12.1.4
headless (import + decompile-all script `_analysis/jcz/scripts/export_decomp.java`), GNU objdump
(mingw32) for focused disassembly, MinGW-w64 i686 gcc 16.2 to build the 32-bit shim.

## Key findings that shaped the shim

1. **Driver conflict is at the function-driver level**: both INF packages claim the same
   `VID_9588&PID_9980/9899`; the board can only have one function driver. WinUSB vs vendor KMDF
   are mutually exclusive — hence the idea to keep WinUSB in the kernel and replace the
   user-mode transport DLL.
2. **Client side is a thin wrapper**: LMCMIO only calls SetupDi + `CreateFileW` + `DeviceIoControl`
   (17 IOCTL codes observed), and builds 12-byte command blocks in user mode. The driver merely
   forwards them to EP 0x02 and returns responses from EP 0x88 (plus EEPROM/NXP on EP 0x01/0x81).
3. **The "dog" is the board itself**: `lmc_GetValidDev` (Lmc1) → `MIO_Open` → `MIO_GetLmcInfo` →
   `MIO_GetSerialNo` (v1 must be 0..7) → `lmc_OpenDriver`… and the check at `EzCad2.exe` that shows
   "Can not find dog!" goes through `MIO_NxpGetDevelopNum` (NXP chip signature `00 00 00 00 04 93 38 AC`)
   and `MIO_EleExecute` NXP blocks. There is no dongle or license file required on the original
   drivers. `DataMgr!gf_GetSoftFunCode()` is a separate software-license flag, which appeared as
   the same dialog only because the board probe failed earlier (EAX-return bug).
4. **MSVC struct-return ABI**: 6-byte `tagResult` is returned through a hidden pointer that must
   also be returned in EAX; `Lmc1` dereferences `EAX`. Missing this caused `lmc_GetValidDev` to
   fail silently with garbage codes.
5. **LMCMIO quirks replicated**: `SetLaserMode(3|4)→1`, `SetTiming` clamping, fixed key tables
   (`gJCZID` / `0x10006050`), `GetState` fixed cmd 7 and reply layout, `Reset` = cmd 3,
   `WriteCmdBuf` reuses the previous command block with cmd `0x19`, axis loops with window message
   pump and cancel codes `0x8c`/`4`.
6. **WinUSB on Win10**: `WinUsb_Initialize` requires `FILE_FLAG_OVERLAPPED`; handle opened on
   `\\?\usb#vid_9588&pid_9899#...#{76650bf0-...}`.

## Regenerating the export list (for a different EzCad2/LMCMIO version)

```powershell
# raw decorated export names:
objdump -p LMCMIO.dll | Select-String '\?MIO_'
# then map each `<mangled> = shim_MIO_<Name>` in shim\src\LMCMIO.def (see _analysis/shim/scripts/gendef.ps1)
```
