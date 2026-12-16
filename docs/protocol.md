# USB protocol of the LMC V2 board (recovered from vendor code)

Sources: `LMCMIO.dll` (client side, what command blocks are built) and `Lmcv2u.sys 5.00.1636.2`
(driver side, how IOCTLs map to USB transfers). Both x86 and x64 builds of the driver share the
same logic; only bitness differs.

## Endpoints (interrupt transfers)

| Endpoint | Direction | Used for |
|---|---|---|
| `0x01` OUT | host→dev | EEPROM/NXP command blocks (4, 13, 14 bytes) |
| `0x02` OUT | host→dev | Main command blocks (12 bytes) and 0xC00-byte list block |
| `0x81` IN  | dev→host | EEPROM/NXP replies (8 bytes for write-ack, 0x40 bytes for data) |
| `0x88` IN  | dev→host | Main command replies (always 8 bytes, first 6 returned to caller) |
| `0x04` OUT, `0x86` IN | — | present in descriptors, not used by EzCad2 2.14.10 path |

Board descriptor requires 4 or 6 valid pipes; `MIO_Open` fails (open_slot fail) if WinUSB
initialization fails.

## Main command channel (`RUN_COMMAND`)

* Request: 12 bytes = 6 × `uint16`: `{cmd, p1, p2, p3, p4, p5}` → written to EP `0x02`.
* Reply: 8 bytes from EP `0x88`. First 6 bytes are returned to the caller as `tagResult`:
  `{uint16 code; uint16 v1; uint16 v2;}` where `code != 0` is an error/NAK from the board
  (examples observed: `2` on unsupported value, `0` success, `0x65` = "no device handle" from shim).
* Exceptions: commands whose first word is `0x10` or `0x3b` do **not** have a reply;
  after writing, success is returned immediately.
* `GetState` is a fixed `{7,0,0,0,0,0}` command followed by 8-byte read from EP `0x88`;
  returned struct is `{code=0, v1=reply[6..7], v2=0}` (state bits live in v1; bit `0x0040`
  means "busy/motion in progress", see axis domain).
* `Reset` is just `RUN_COMMAND` with block `{3,0,0,0,0,0}`.

## Command codes (from LMCMIO wrappers, verified against decompilation)

| MIO_* | cmd | notes |
|---|---|---|
| DisableLaser / EnableLaser | `2` / `4` | |
| ExecuteList | `5` | start marking list |
| SetPwmPulseWidth | `6` | p1=value |
| GetVersion | `7` | p1=1; reply v1=0x2301 on tested board |
| GetSerialNo | `9` | reply v1=card index 0..7 (`0x0007`+v2 on tested board) |
| GetListStatus | `10` | |
| GetPositionXY | `0x0c` | |
| GotoXY | `0x0d` | p1=x, p2=y |
| LaserSignalOff / On | `0x0e` / `0x0f` | |
| ResetList / RestartList | `0x12` / `0x13` | |
| WriteCorTable prelude | `0x15` | p1 = table present; then 65×65 × cmd `0x10` |
| SetControlMode | `0x16` | p1=value |
| SetDelayMode / SetMaxPolyDelay | `0x17` / `0x18` | |
| SetEndOfList | `0x19` | also sent in `WriteCmdBuf` loop |
| SetFirstPulseKiller | `0x1a` | |
| SetLaserMode | `0x1b` | LMCMIO remaps value 3/4 → 1 |
| SetTiming | `0x1c` | LMCMIO clamps 0→1, >255→255 |
| SetStandby | `0x1d` | p1=a,p2=b,p3=flag |
| SetPwmHalfPeriod | `0x1e` | |
| StopExecute / StopList | `0x1f` / `0x20` | |
| WritePort | `0x21` | p1, p2 |
| WriteAnalogPort1/2/X | `0x22`/`0x23`/`0x24` | port 2: p1=0,p2=value |
| ReadPort | `0x25` | reply v1=port state (0x32 on tested board) |
| SetAxisMotionParam / OriginParam | `0x26` / `0x27` | |
| AxisGoOrigin | `0x28` | p1=a |
| MoveAxisTo | `0x29` | p1=dist.lo16, p2=(dist>>16) \| (axis!=0 ? 0x4000 : 0) |
| GetAxisPos | `0x2a` | |
| GetFlyWaitCount | `0x2b` | p1=(out!=0); `*out=(v2<<16)\|v1` when code==0 |
| GetMarkCount | `0x2d` | p1=(out!=0); same unpacking |
| SetFpkParam2 | `0x2e` | |
| SetFlyRes | `0x32` | built via MIO_NewCmd block |
| IPG_OpenMO / IPG_GetStMO_AP | `0x33` / `0x34` | |
| ENABLEZ | `0x39` (on) / `0x3a` (off) | |
| SETZDATA | `0x3b` | pre-checked with GetState; no reply |
| SetSPISimmerCurrent | `0x3c` | |
| SetFpkParam | `0x62` | |
| WriteCorTable entries | `0x10` | 4225 blocks: `{0x10, x, y, first?0:1, 0, 0}` |

Some wrappers exist as exported functions but were never observed on the wire in EzCad2 init
(e.g. `SetFpkParam*`, `SetStandby`, analog outputs, `GotoXY`) — they are thin `RUN_COMMAND`
wrappers with arguments taken from LMCMIO decompilation.

## Block transfer of the marking list

`MIO_WriteCmdBuf(board, buf)` (0xC00 bytes):
1. write 0xC00 bytes to EP `0x02`;
2. send 12-byte block = last command block with word0 = `0x19` to EP `0x02` (up to 100 tries);
3. read 8-byte reply from EP `0x88` (up to 1000 tries);
4. return first 6 bytes of reply.

`MIO_TransferDataZ(board, buf, len)` requires `len == 0xC00` and just writes the block.

## EEPROM channel (EP 0x01 / 0x81)

* Read (`MIO_ReadEpprom`/`ReadAllEpprom`): send 4 bytes `{07 00 01 00}` → read 0x40 bytes from
  EP `0x81`. Response layout has `resp[0x3f] == 0` when valid (vendor driver's check).
* Write (`MIO_WriteEpprom`, `ModifyEpprom`, `EarseEpprom`, `EppromSetMark`):
  14 bytes `{07 00 00 00 <payload 10 bytes>}` → read 8-byte reply (up to 3 tries) expecting
  `w0==7, w1==0, w2==0`. Payloads (from driver): Modify `{20 11 22 33 44 55 66 77 88 ff}`,
  Erase `{00 ff ff ff ff ff ff ff ff ff}`, SetMark `{10 <8 bytes> ff}`.
  **Blocked in the shim by default** (`LMC_ALLOW_EEPROM_WRITES=0`): untested on hardware.
* `MIO_EppromSetTimeStamp`: vendor driver has no handler for its IOCTL — shim returns 0 (same effect).

## NXP channel and the board "key" (dog)

The board is the license key; there is no dongle or license file. `Lmc1` checks it through NXP
commands and compares a fixed signature.

* `MIO_ReadNxp(board, buf, 0x40)`: send 4 bytes `{09 00 00 00}` to EP `0x01`, read `0x40` bytes from
  EP `0x81`. (Before any `WriteNxp` the board answers `24 00 00 20 ...`; after select commands the
  replies are framed differently — see below.)
* `MIO_WriteNxp(board, buf, 0x42)`: request is a 0x42-byte structure:
  `w0==8` at offset 0, `length` at offset `0x40` (< `0x41`); shim sends `length` bytes to EP `0x01`
  and reads 8-byte replies (up to 10 tries) until `w0==8 && resp[2]==buf[2]` (echo check).
* `MIO_NxpGetDevelopNum(board, out8, 8)`:
  request `{08 00 | 00 | 08 00 | a0 68 | 00.. | 10 00}` length at 0x40 = 13 → `WriteNxp`;
  `Sleep(50)`; `ReadNxp`; require `w0 == 0x12`; result = reply bytes `[2..9]`.
  On tested LMC V2 board this returns exactly `00 00 00 00 04 93 38 AC` — the constant
  `Lmc1` compares against (`IsValidDev`/dog check at `Lmc1` +0x…, value `-0x53c76cfc`).
  If the board does not look like that, EzCad2 prints "Can not find dog! Soft will work at demo state".
* `MIO_EleExecute(board, name, in, inlen, out, outlen, &outlen)`:
  1. cached `name` (e.g. `jczMod2`, `jczMod1`, ≤16 chars): if changed, send NXP select string:
     request `{08 00 | 00 | (L+8) | 90 30 | 0,0 | L | name...}` length `L+13`, `Sleep(50)`, read
     validated reply;
  2. data block: request `{08 00 | 00 | (n1+8) | 90 3a | 0,0 | n1 | data}` length `n1+13`
     (n1 ≤ 0x33), `WriteNxp`, `Sleep(100)`, validated `ReadNxp`;
  3. validated read = `w0 = N` in `[2..0x3e]`, `rsp[N]==0 && rsp[N+1]==0`;
     reply = `rsp[2 .. 2+N-2]`, length `N-2` (capped to caller buffer, stored in `*outlen`).
  These calls are used during EzCad2 initialization to read NXP configuration blocks.
* `MIO_Verify(board)`: the vendor driver does **not** talk to USB here; it compares the constant
  16-byte `gJCZID` (identical to the table at `LMCMIO.dll+0x10006050`) and sets an
  "authorized" flag used to gate `TRANS_COMMAND`. The shim returns `code=0` unconditionally —
  authorization is a driver-side concept only, the board itself does not need it.

## Axis motion (`MoveAxisTo`, `AxisGoOrigin`)

Both follow the same pattern as original LMCMIO:

1. send command (`0x29` / `0x28`); if `code != 0` return it;
2. `Sleep(1)` and poll `GetState` until `code == 0 && (v1 & 0x0040) == 0`;
3. if a `CWnd*`-like object was passed (`wnd`): pump its message loop via
   `PeekMessageW(&msg, *(HWND*)((char*)wnd + 0x20), 0, 0, PM_REMOVE)`;
   `WM_KEYDOWN/WM_SYSKEYDOWN` with `VK_ESCAPE (0x1b)` or `VK_SPACE (0x20)` cancels:
   `MIO_Reset(board)` then return `{code=0x8c, v1=state.v1, v2=state.v2}`;
4. `AxisGoOrigin` also has a timeout in seconds (arg3): when elapsed > timeout →
   `MIO_Reset(board)` then return `{code=4, v1=state.v1, v2=state.code}`.
   `MoveAxisTo` waits indefinitely.

Command arguments:
* `MoveAxisTo(board, axisFlag, dist, wnd)` → `{0x29, dist & 0xffff, (dist>>16) | (axisFlag?0x4000:0), 0,0,0}`.
* `AxisGoOrigin(board, arg, timeoutSec, wnd)` → `{0x28, arg, 0,0,0,0}`.

These loops were ported from the decompiled original but **not exercised on hardware** (no axis
hardware was attached during testing); they are byte-for-byte identical to the original logic.
Note: the loop relies on the board clearing `v1 & 0x0040`; if a board never clears it, cancel with
ESC or wait for timeout.

## Loader firmware upload (PID `9980` -> `9899`)

The board loads its firmware into RAM: after power-up it enumerates as `PID_9980` (loader) and
must be programmed once; then it re-enumerates as `PID_9899` (controller). The vendor driver did
this in `EvtDevicePrepareHardware` (`FUN_00016f10` -> `FUN_000173d0`); LightBurn does the same in
its own code. The shim now does it too (`shim_usb.c: fw_upload`), automatically, when the opened
WinUSB interface path contains `pid_9980`.

URB decoding of `FUN_000173d0`: the driver builds a `_URB_CONTROL_VENDOR_OR_CLASS_REQUEST`
(`Length=0x50`, `Function=URB_FUNCTION_VENDOR_DEVICE=0x17`, `TransferFlags=0`/OUT, `wIndex=0`,
`RequestTypeReservedBits=0`, `Request=0xA0`) and sends it synchronously with a 5 s timeout.
On the wire this is a **vendor control OUT transfer**:

| Step | bmRequestType | bRequest | wValue | Data |
|---|---|---|---|---|
| INIT | `0x40` | `0xA0` | `0xE600` | 1 byte `0x01` |
| chunks | `0x40` | `0xA0` | `entry.wValue` | `entry.len` bytes |
| FINAL | `0x40` | `0xA0` | `0xE600` | 1 byte `0x00` |

Chunk table: 22-byte entries starting at driver VA `0x14440` (x86 build file offset `0x4440`):
`[0]` = length byte, `[2..3]` = `wValue` (little-endian), `[4]` = terminator flag (non-zero ends
the list; that entry is not sent), `[5..]` = data. The image contains **298 chunks**
(e.g. first `wValue=0x0E42`, len 10), extracted into `shim/src/firmware_blob.h` by
`shim/scripts/extract_fw.ps1`. After FINAL the device drops off the bus and reappears as `9899`;
the shim waits up to 20 s (200 x 100 ms) re-enumerating interfaces and opens the `pid_9899` one.

## Timing, retries, error codes seen

| Item | Value |
|---|---|
| Pipe read/write timeout (WinUSB) | 1000 ms (drain at open: 120 ms) |
| `NxpGetDevelopNum` delays | 50 ms |
| `EleExecute` delay | 100 ms |
| `WriteCmdBuf` retry loops | 100 (send `0x19`), 1000 (read result) |
| `WriteNxp` read retries | 10 (original driver: 3; increased to skip stale packets) |
| `GetState` "busy" bit | `v1 & 0x0040` |
| Result codes seen | `0` ok; `2` board rejects parameter; `4` timeout (axis); `0x8c` cancelled (axis); `0x65` shim: no device handle; `0x22` shim: simulation/not implemented |
| Stale IN packets | device keeps an unread reply in EP FIFO across process exits; shim drains EP `0x81`/`0x88` on open |
| Pipes on open | `WinUsb_ResetPipe` for EP `0x02`, `0x01`, `0x88`, `0x81` before the drain |

## `MIO_SetSysParam` (export added in the EzCad2 2.14.11-era `LMCMIO.dll`, 40 960 B)

`int __cdecl MIO_SetSysParam(unsigned char board, unsigned char *in, unsigned int inlen,
unsigned char *out, unsigned int outlen)`. Randomized device self-check over the NXP channel;
result: `out[tick&0x3f]` = 0 on success / 1 on failure, `out[1]` = that index (if the masked tick is
< 2 the index becomes `0x1f`), the rest is filled with `(byte)(i + tick)`. `tick = GetTickCount() %
0xff`; `sel = tick % 19` picks the branch:

* `sel < 14`: request `0x42` bytes `{08 00 00 08 00 <cmd16> <idx16> 00 00 <len16> ... 0d 00}` where
  `cmd16` is `0x0680` for `sel < 11` (`idx = sel`, except `sel==6 → 4`; `len16` = 2 for sel 3/9,
  4 for 4/5/6, 8 for 1/7, else 1) and `0x3c90` for `sel 11..13` (`idx = sel-11`, `len16 = 0x10`).
  Expected first reply byte (`ReadNxp`, 0x40 bytes): `0x3e` means error; otherwise 4 for sel 3/9,
  6 for sel 4/5/6, 0x0a for sel 1/7, 3 for sel 0/2/8/10, 9 for sel 11..13.
* `sel >= 14`: send `jczMod1` string block (`0x3090`, len 7, field `0x0f`) and expect reply byte
  `0x02`; then send a `0x3a90` block (same format as `EleExecute`) with a `GetTickCount()`-filled
  payload: `sel 14/15` → 8/16 random bytes (`buf[1] = len`, expect shifted reply byte 1 == len and
  length ≥ 2), `sel 16` → 0x24 bytes, `sel 17` → 0x0c bytes, `sel 18` → 0x22 bytes (if `buf[0] < 2`
  set to 8); for 16..18 expect payload length == 2.

On an LMC V2 board (`0x2301`) these new NXP probes are not understood and stall the V2 command
channel (EP `0x02` writes time out, `err=121`) until power cycle — use EzCad2 2.14.10 with LMC V2
boards. Not called during a normal 2.14.11 startup (log shows zero calls).

