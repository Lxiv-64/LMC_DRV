# Vendor driver reference (`Lmcv2u.sys` 5.00.1636.2)

Not used by the shim at runtime — kept as reference for anyone extending the shim or debugging
the board with the vendor driver bound. Recovered from the x86 build (`JCZDriverAllInOne\Lmcv2u.sys`)
which is logically identical to the x64 build (`X64AMD_LmcV2u\Lmcv2u.sys`).

## Device interface

`WdfDeviceCreateDeviceInterface(&GUID, NULL)` with
`{8BC4C1E1-1DC9-11D9-A23C-000B6A23DC28}` (GUID bytes at driver VA `0x142fc`).
LightBurn's WinUSB INF publishes `{76650bf0-545c-4b30-b652-f62991fc89e9}` instead; the shim returns
this WinUSB GUID from `MIO_GetClassGUID`.

## IOCTL map (vendor codes, not CTL_CODE)

Dispatcher: `FUN_00017690` (`EvtIoDeviceControl`), default `STATUS_INVALID_DEVICE_REQUEST`.

| IOCTL | Driver handler | Meaning |
|---|---|---|
| `0x222000` | `FUN_000128e0` | RUN_COMMAND, send-only |
| `0x222004` | `FUN_00011090` | read 8 bytes from EP 0x88 and return |
| `0x222008` | inline | copy configuration/descriptor buffer |
| `0x222010` | `FUN_00017c70` | ResetDevice (restart pipes) |
| `0x99982004` | `FUN_000127a0` | GET_LMC_INFO (16-byte slot map) |
| `0x99982008` | `FUN_00011360` | RUN_COMMAND with reply (same as 0x14/0x24) |
| `0x99982010` | `FUN_00011230` | GetLmcState (fixed cmd 7) |
| `0x99982014` | `FUN_00011360` | RUN_COMMAND with reply (MIO_Cmd) |
| `0x99982018` | `FUN_00011640` | WriteCmdBuf: 0xC00 bytes + cmd 0x19 loop |
| `0x9998201c` | `FUN_00011940` | TransferDataZ variant |
| `0x99982020` | `FUN_00011940` | TransferDataZ: 0xC00 bytes |
| `0x99982024` | `FUN_00011360` | RUN_COMMAND (MIO_NewCmd) |
| `0x99982028` | `FUN_000125d0` | EnableHardware: compare 16-byte ID with `gJCZID`, set authorized |
| `0x99982080`, `0x99982090` | `FUN_00011ae0` | ReadEpprom (0x40 bytes) |
| `0x99982084` | `FUN_00011e80` | WriteEpprom (10-byte payload) |
| `0x99982088` | `FUN_000121a0` | ModifyEpprom (fixed payload) |
| `0x9998208c` | `FUN_00012240` | EarseEpprom (fixed payload) |
| `0x99982094` | `FUN_000122e0` | EppromSetMark |
| `0x99982098` | `FUN_00012450` | EppromGetMark |
| `0x999820c0` | `FUN_00012cb0` | WriteNxp (0x42-byte request) |
| `0x999820c4` | `FUN_00012aa0` | ReadNxp (0x40 bytes) |
| `0x999820cc` / `0x999820d0` | `FUN_00012fc0` | HW Control enable=1/0 |

Used by EzCad2 2.14.10 (via our shim's observation): `0x99982010`, `0x99982014`,
`0x99982024`, `0x99982008`, `0x99982018`, `0x99982020`, `0x99982028`, `0x99982080/90`,
`0x99982084`, `0x99982088`, `0x9998208c`, `0x99982094`, `0x99982098`, `0x9998209c` (client asks
but driver has **no handler** → fails), `0x999820c0`, `0x999820c4`.
Not used by this EzCad2 build: `0x222000..0x222010`, `0x99982004`, `0x9998201c`,
`0x999820cc/d0`.

## Driver data constants (x86 build addresses)

| VA | Value | Meaning |
|---|---|---|
| `0x142fc` | GUID bytes | device interface `{8BC4C1E1-1DC9-11D9-A23C-000B6A23DC28}` |
| `0x14330` | 7 | EEPROM command header word |
| `0x14334` | 8 | NXP write command header word |
| `0x14338` | 9 | NXP read command word |
| `0x1434c` | 8 | reply read length (EP 0x88) |
| `0x14350` | 12 | command block length |
| `0x1442c` | `12 d6 cb b3 df 79 92 47 82 d4 d6 65 1d c4 ee 75` | `gJCZID` (same table at `LMCMIO.dll+0x10006050`) |
| `0x14440` | 22-byte entries | firmware chunk table for loader PID 9980 (`len, wValue, last-flag, data`; first chunk wValue `0x0E42`) |
| `0x14428` | 3 | debug level |

## Pipe context layout (driver)

`+0x30`=EP 0x01 OUT, `+0x34`=EP 0x02 OUT, `+0x2c`=EP 0x81 IN, `+0x38`=EP 0x04 OUT,
`+0x3c`=EP 0x86 IN, `+0x40`=EP 0x88 IN.

## Firmware upload (now implemented in the shim)

`EvtDevicePrepareHardware` → `FUN_00016f10` → if VID/PID = `0x9588:0x9980` (loader):
`FUN_000173d0` walks the chunk table at `0x14440` and sends a vendor control OUT transfer per
chunk via a `_URB_CONTROL_VENDOR_OR_CLASS_REQUEST` (URB `Length=0x50`,
`Function=0x0017`, `Request=0xA0`, `TransferFlags=0`, `wIndex=0`):
INIT (`wValue=0xE600`, data `01`) → 298 table chunks (`wValue` from entry `[2..3]`, data from
`[5..]`, `len` from `[0]`; loop stops at entry with flag `[4] != 0`) → FINAL (`wValue=0xE600`,
data `00`). Then the device re-enumerates as `0x9588:0x9899`. The shim implements the same
sequence (`fw_upload`, `shim/src/firmware_blob.h`) and automatically handles a loader-state board
on open. Fallback for recovery: vendor driver (`shim/scripts/switch_drv.ps1 -which vendor`) or
LightBurn once.
