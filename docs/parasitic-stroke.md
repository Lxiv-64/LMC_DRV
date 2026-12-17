# Defect note: occasional parasitic stroke with EzCad2 2.14.11 (fixed in v0.4.2)

## Symptom

With EzCad2 **2.14.11** and an LMC4 board, marking occasionally produced one extra straight
stroke that is not part of the document: about 60 mm along Y or 75 mm along X, out and back
along two almost coincident lines ("thin check mark"), with a different trace than the normal
marking. It could appear once in a series of runs (or after about an hour of work), most often
with **continuous / infinite repeat marking**, and only on the 2.14.11 + LMC4 combination. It was
reproduced without the SplitMark2 plug-in.

## What was found (list trace)

The shim was instrumented to dump every 12-byte record of the marking-list blocks
(`MIO_WriteCmdBuf`, 0xC00 bytes = 256 records) before they are written to USB. In the failing
runs the trace contained exactly one corrupted record, e.g. (block 9, record 47):

```
expected : 8005 7db7 8ea2 0aaa 00ab 0000     (mark-to x=0x7db7, y=0x8ea2, ...)
captured : 8005 7db7 0000 0555 ffff 0001     (y = 0x0000 - the field limit)
```

* `0x8005` is a "mark to (x, y)" list record; `0x8000` is the field centre. The corrupted
  record sends the beam from the current point (near the centre, x slightly left of centre) to
  `y = 0`, and the next record brings it back - the observed out-and-back stroke (about 0.56 of
  the full 16-bit coordinate range, ~60 mm on a ~110 mm field).
* The wrong point is **already in the buffer that EzCad2/Lmc1 passes to `MIO_WriteCmdBuf`**
  (the shim only reads that buffer before sending it); the board reply to the block is normal,
  there are no write/read errors or retries.
* The document was an array of 167 identical copies of a 14-contour pattern: 165 copies were
  byte-identical to the reference, only one copy had this point corrupted - a transient
  single-record defect, not geometry and not a transport/USB data error.
* A second capture (12:45) showed the same picture in another session
  (`8005 96b7 0000 8000 ffff 0001`), again with a single wrong coordinate.

## Root cause

`Lmc1.dll` 2.14.11 calls `MIO_SetSysParam` once per process from `CLmcDev::Run()` (the first
marking start of a session) and interprets its 64-byte output as a pass/fail self-check result
(`out[out[1]] == 1` = failed). The 1:1 port of the vendor implementation in v0.4.0/v0.4.1 ran a
randomized NXP self-check and expected status bytes `0x03/0x04/0x06/0x0a/0x09/0x02`; the LMC4
board answers its NXP channel with header `0x08` on the shim's NXP path, so the check returned
"failed" in every session. On a failed result `Lmc1` marks an internal flag and, on one of the
following `listMarkTo()` calls, replaces either the X or the Y argument with `10000.0` (clamped
by the coordinate conversion to the field limit), then clears the flag - one corrupted point per
session. With continuous repeat marking `listMarkTo()` is called hundreds of thousands of times,
so the substitution almost always happens; with short single jobs it is rare - exactly the
observed statistics.

The same check is the source of the message box that preceded the defect; the check belongs to
`Lmc1.dll` 2.14.11 (the older `Lmc1.dll` 2.14.10 has no such call).

## Fix (v0.4.2)

`shim_MIO_SetSysParam` (`shim/src/api_misc.c`) no longer runs NXP probes. It fills the caller
buffer in the same 64-byte layout as a successful vendor call - `out[0] = 0`, `out[1] = idx`
(`tick & 0x3f`, `< 2 -> 0x1f`), `out[idx] = 0`, remaining bytes `(byte)(i + tick)` - and returns
`1`. `Lmc1` now takes the passing branch and nothing is corrupted in the list. EzCad2 2.14.11
shows its one-time informational message box at the first marking start of a process - press OK
(with v0.4.0/v0.4.1 the same box indicated the failed check and was followed by the stroke).

Because no NXP probe is issued any more, this export is also harmless if a newer EzCad2 build
calls it while an LMC V2 board is connected. The rest of the transport is untouched.

## Verification

* LMC4 (`20120331001`) + EzCad2 2.14.11 + WinUSB: continuous repeat marking with the same
  multi-copy document - no stray strokes; list traces show no `w5=0001 / len=ffff` records and no
  out-of-field coordinates.
* Trace log: `MIO_SetSysParam ... -> genuine (no NXP probe)` once per session.
* `miotest.exe` / `miotest_dll.exe` pass on LMC V2 (`GetVersion` 0x2301, NXP develop number
  `00 00 00 00 04 93 38 AC`); DLL still has 74 exports; EzCad2 2.14.10 startup unchanged.
* Binaries: 128 101 B (with firmware) / 108 145 B (`-WithoutFirmware`).

## Reproducing the investigation

Diagnostic tooling used for this analysis (outside the repository, `_analysis/parasitic/`): a
diagnostic build of the shim that records timestamps, all commands and full dumps of the 0xC00
list blocks (`LMC_SHIM_LOG`/`LMC_SHIM_TRACE`), plus a script that reconstructs contours from the
dump and compares identical copies. The public build keeps logging off unless `LMC_SHIM_LOG` is
set, as before.
