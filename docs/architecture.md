# Architecture

## Original stack

Two EzCad2 generations exist and they are paired with different boards
(`GetVersion` v1: `0x2301` = LMC V2, `0x2302` = LMC4):

| EzCad2 build | `Lmc1.dll` imports from `LMCMIO.dll` | `LMCMIO.dll` | Board |
|---|---|---|---|
| 2.14.10 (2018-01-03) | 59 functions | 36 864 B, 73 exports, `MIO_NxpGetDevelopNum` reply header `0x0012` | LMC V2 |
| 2.14.11 (2021-02-24) | 57 functions, **includes `MIO_SetSysParam`** | 40 960 B, 74 exports, same protocol + `MIO_SetSysParam`; on LMC4 the DEVNUM reply header is `0x0008` and 2.14.11 continues without a "dog" dialog | LMC4 |

`Lmc1.dll` imports the MIO functions **by name** from `LMCMIO.dll` at load time, so a missing
export aborts process start-up with a system dialog owned by `csrss` ("entry point not found") that
does not belong to the app window list. The shim exports all 74 names, which loads under both
`Lmc1.dll` builds (extra exports are harmless).

```
EzCad2.exe
 ├─ imports CLmcDev::* from Lmc1.dll (JCZ SDK)         [EzCad2 imports Lmc1.dll: ~ many CLmcDev/gf_* functions]
 │    └─ Lmc1.dll (2.14.10) imports 59 MIO_* functions from LMCMIO.dll
 │       Lmc1.dll (2.14.11) imports 57 MIO_* functions (incl. MIO_SetSysParam)
 └─ imports CLmcDev::EleExecute from Lmc1.dll directly (used during init and config reads)

LMCMIO.dll (vendor, x86, MFC42u, 1.0.0.1, 2005; 2.14.11 build: 2018-12, 40 960 B)
 ├─ imports: SetupDiGetClassDevsW, SetupDiEnumDeviceInterfaces,
 │           SetupDiGetDeviceInterfaceDetailW, SetupDiDestroyDeviceInfoList,
 │           CreateFileW, DeviceIoControl, CreateMutexW("Mio_MutexDevio"), ...
 └─ opens device by JCZ device interface GUID {8BC4C1E1-1DC9-11D9-A23C-000B6A23DC28}
    (GUID published by vendor KMDF driver Lmcv2u.sys via WdfDeviceCreateDeviceInterface)
    and issues DeviceIoControl with vendor codes 0x99982xxx / 0x2220xx.

Lmcv2u.sys (vendor KMDF 1.9, x64 for Win10; the x86 variant in JCZDriverAllInOne only loads on 32-bit OS)
 ├─ EvtDevicePrepareHardware: firmware upload for loader PID 9980 -> device re-enumerates as 9899
 ├─ EvtIoDeviceControl: maps 20 vendor IOCTLs onto USB transfers (see ioctl-map.md)
 └─ WdfDeviceCreateDeviceInterface({8BC4C1E1-1DC9-11D9-A23C-000B6A23DC28})
```

LightBurn's driver package `EzCad2Driver\ezcad2.inf` binds the same `VID_9588&PID_9980/9899`
to `winusb.inf` and sets `DeviceInterfaceGUIDs = {76650bf0-545c-4b30-b652-f62991fc89e9}`.

## What the shim changes

`LMCMIO.dll` is the only vendor module replaced. It is a drop-in DLL in the EzCad2 directory that

* exports 74 MSVC-decorated `MIO_*` symbols (see `shim/src/LMCMIO.def`): the 73 of `LMCMIO.dll`
  1.0.0.1 plus `?MIO_SetSysParam@@YAHEPAEI0I@Z` from the 2.14.11-era build;
* returns `{76650bf0-545c-4b30-b652-f62991fc89e9}` from `MIO_GetClassGUID`, so `Lmc1.dll`'s own
  `SetupDi*` enumeration and `RegisterDeviceNotificationW` work against the WinUSB interface
  (no INF or registry edits needed);
* opens the device with `CreateFileW(..., FILE_FLAG_OVERLAPPED)` + `WinUsb_Initialize` and
  implements every `MIO_*` call over `WinUsb_WritePipe`/`WinUsb_ReadPipe` using the same USB
  sequences the vendor driver used (recovered by decompilation — see `protocol.md`).

Everything else (`EzCad2.exe`, `Lmc1.dll`, `DataMgr.dll`, marking logic, UI, license checks) is
untouched. The USB driver stack is the stock signed WinUSB driver.

## ABI notes (important for maintainers)

* All exports are `__cdecl` (MSVC C++ mangling of free functions).
* Functions returning `struct tagResult` (6 bytes: `{uint16 code; uint16 v1; uint16 v2;}`) use the
  MSVC hidden-return-pointer convention: hidden pointer is the **first** (leftmost) argument, and
  the callee **must return that pointer in EAX** (callers dereference `eax` immediately).
  In C: `tagResult* __cdecl shim_MIO_X(tagResult* ret, ...) { ...; return ret; }`.
  This was the root cause of the initial "Can not find dog" failure (`lmc_GetValidDev` read garbage
  as the result code and never called `MIO_GetSerialNo`).
* `struct _GUID` (16 bytes) is returned the same way (`MIO_GetClassGUID` returns the pointer in EAX).
* 32-bit process/DLL only (EzCad2 is x86). WinUSB API is loaded dynamically from `winusb.dll`
  (SysWOW64), SetupAPI is linked.
* `WinUsb_Initialize` on Windows 10 requires the device handle to be opened with
  `FILE_FLAG_OVERLAPPED` (otherwise error 6 / ERROR_INVALID_HANDLE).
* `WinUsb_ReadPipe`/`WritePipe` with `NULL` OVERLAPPED on an overlapped handle behave synchronously.

## State kept by the shim

* `g_boards[8]` — one slot per interface enumeration index, same order semantics as original
  (`MIO_GetLmcInfo` returns `map[i] = slot used`, `MIO_GetDevHandle(i)` returns slot handle).
* `g_last_blk[6]` — last 12-byte command block (driver keeps the same global buffer and reuses it
  when sending the `0x19` block-complete command in `WriteCmdBuf`).
* `g_sim` — set by `MIO_Open(nonzero)`; demo/simulation mode returns minimal canned values.
* Recursive `CRITICAL_SECTION` (`shim_lock`/`shim_unlock`) — mirrors original `Mio_MutexDevio`,
  serializes USB transaction pairs (some `MIO_*` call other `MIO_*`, recursion is intentional).
* Stale-packet drain on open: short-timeout reads on EP 0x81/0x88 discard replies left over from a
  previous process/session (device keeps an unread IN packet in its endpoint FIFO); pipes are
  additionally reset with `WinUsb_ResetPipe` on open.
* `MIO_SetSysParam` (2.14.11 export): called by `Lmc1.dll` 2.14.11 once per process from
  `CLmcDev::Run()` (first marking start); its 64-byte output is read as a pass/fail self-check
  result. The shim fills it with a passing result (`out[0]=0`, `out[1]=idx`, `out[idx]=0`,
  other bytes `(byte)(i + tick)`, return 1) and issues **no NXP probes**: the vendor NXP
  self-check expects status bytes that other board generations (LMC4 answers with header `0x08`)
  do not return, and a failed result made 2.14.11 corrupt one coordinate in a later
  `listMarkTo()` call — the parasitic stroke of v0.4.0/v0.4.1, see `docs/parasitic-stroke.md`.

## Multiple boards / hotplug

* Slots = `SetupDiEnumDeviceInterfaces` index; up to 8 (`MAX_BOARDS`), same as vendor driver/SDK.
* `MIO_Open` opens slots until the first enumeration failure; `MIO_OpenNewDev` finds the first free
  slot. `MIO_GetLmcInfo` reports the map, `MIO_GetSerialNo` returns the card number (v1) used by
  `lmc_GetValidDev` (must be 0..7).
* Hotplug notifications: `Lmc1.dll` registers `RegisterDeviceNotificationW` on the GUID returned by
  `MIO_GetClassGUID` (WinUSB GUID). Device arrival/removal handling was not tested live.
