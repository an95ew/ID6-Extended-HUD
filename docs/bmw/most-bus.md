# MOST bus: sending to the cluster and through the diagnostic tunnel

MOST is the ring that links head unit, cluster, amplifier and others. A program on the head unit sends through BMW's MOST server, not to the hardware. Tags and reference car: [README](README.md).

## The way in

```text
your program ──DSI──▶ DSYSMOSTServer (on hu-jacinto) ──MOST──▶ device 0x0101 ─┬─ 82/00 cluster picture
                                                                               └─ 82/02 windscreen display
```

- The client library is `libsys_dsi_colibry*.so`. There is no public header; [`native/src/most/`](../../native/src/most/) in this repository is a small working client (MIT). Load the
  library at run time so your program starts without it. [verified]
- It works the same from both computers of a split head unit. From `hu-omap` set `LD_LIBRARY_PATH=/lib:/usr/lib:/boot/lib:/opt/sys/lib`. [verified]
- Steps: connect → name the client → register the target key (`function block << 8 | instance`, so `0x8202`) → wait until the target is reported up → send. Unregister target and client before you leave. [verified]
- The MOST server runs inside the process `HUJacintoStage1`: 2.7 % CPU at rest, about 5.7 % while we sent 5 KB/s. [verified]
- Take the target's device address from the server's registry instead of writing it into your code.

## Message types

| Type | Name | Meaning for you |
|---|---|---|
| `6` | StartResultAck | what you send |
| `D` | ResultAck | **success on the reference car** [verified] |
| `C` | Status / Result | success too [static] |
| `A` | ProcessingAck | still working, keep waiting [static] |
| `9` | ErrorAck | refused [static] |
| `F` | Error | refused, may lack the handle [verified] |

## Drawing terminal, function block `0x82`

All numbers big-endian. `H` is the surface handle, two bytes, always first. Answers are matched by function and handle.

| Function | Name | Payload | Tag |
|---|---|---|---|
| `0x204` | SetVisibility | `H, 0 or 1` | [verified] |
| `0x20E` | SwitchVisibility | `H old, H new` | [verified] |
| `0x210` | TextareaSetText | `H, 00, UTF-16BE text, 0000`; at most 32 characters | [verified] |
| `0x218` | ImageSetLineColor | `H, index`; `0` is refused | [verified] |
| `0x219` | ImageSetLineWidth | `H, width` | [verified] |
| `0x21B` | ImageSetFillColor | `H, index` | [verified] |
| `0x21C` | ImageSetFillMode | `H, mode` | [static] |
| `0x21D` | ImageAddPolygon | `H, id u16, kind (2 or 3), n, n × (x u16, y u16)`; n 1–99 | [verified] to 58 points |
| `0x21E`, `0xC09` | ImageAddCircle, …Diameter | 19 bytes, angles in 1/20 degree | [static] |
| `0x220` | ImageRemoveAllItems | `H` | [verified] |
| `0x227` | PotentiometerSetValue | the factory distance bar | [emulated] |
| `0xC04` | ImageGetSize | `H`, or `H, 01`; the 6WB answers both with `H, width, height` | [verified] |
| `0xC05` | ImageAddBitmap | below | [verified] |
| `0xC06` | ImageSetPositionRotation | moves only the factory arrow, not your picture | [emulated] |

`0x215` (rotation) and `0x21F` (remove one item) have names but are not registered in the BO03 firmware. [emulated]

### Pictures

```text
H u16 | x i16 | y i16 | type | part | parts | 01 | [width u16 | height u16] | pixels … | zero bytes up to a multiple of 8
```

- `type`: `01` = as wide as the surface; `81` = width and height come first. `part` counts from 1. The cluster draws after the last part. `x`, `y` shift the picture and may be negative. [verified] / shift [emulated]
- A header of `01 01 00 01` is taken as well for a single call. [verified] A wrong last byte gives ErrorAck `06 04`. [reported]
- Pixels on a **6WB** (32 bit), each `A B G R`: byte `80 | n`, one pixel = a run of n (2–127); byte `n`, n pixels = n different ones (1–127). Rows follow each other and runs may cross row ends. At least one zero byte ends it. [verified]
- Pixels on a **6WA** (16 bit, ARGB 1555): other packing, type `83`, segments of at most 438 B. [reported: iDriveDeck, st1ng]
- Moving a stored picture with one 18-byte call: same handle, new x and y, part 2 of 2, 8 zero bytes. [emulated]

A C encoder with tests: `hud_rle32` in [`hud_proto.c`](../../native/src/hud/hud_proto.c).

**Making pictures small.** Only runs are cheap: 5 bytes for up to 127 equal pixels, against 4 bytes for every single different one. Soft edges are what costs. Give hidden pixels (under an opaque
surface) whatever value makes the neighbouring run longer. That took our moving picture from 651 to 367 B with practically the same look.

## Limits

| | Value | Tag |
|---|---|---|
| Throughput, queued pictures | about 7.7 KB/s | [verified] |
| Calls waiting for an answer | 32 without errors; the packaged HUD worker we read uses 3 | [verified] / [static] |
| Our timeouts | 1.5 s a call, 5 s a batch of at most 48 calls: choices of the software, not of the bus | [static] |

More speed figures: [windscreen-hud.md](windscreen-hud.md#speed).

## Traps

- **Accept answer type `D`.** A sender that waits only for `C` drops every answer and runs into timeouts, and it looks as if drawing were forbidden. This cost us a whole car session. [verified]
- **An error without a handle.** Line colour `0` is refused with `F`, `04 00 00`. It can't be matched, so the call seems to time out. Log the raw answers. [verified]
- **Two senders freeze the display.** [reported] Check that no other display app is running.
- **Don't draw while answers wait.** On the slow CPU a long calculation delays reading the answers, and calls time out although the car answered. [verified]
- **`fork()` fails** in a program with threads, and the DSI library starts threads. Use `posix_spawn()`. [verified]
- **Logging slows you down.** Printing each call over SSH made frames about a third slower. Measure without it. [verified]

## Diagnostic tunnel

If the car has no diagnostic gateway on the network cable, an engine request can go through MOST. [verified] for engine control `0x12`

| | |
|---|---|
| Target | function block `0x06`, instance `0xF0`, function `0x050`; sent with message type `0` (Set), the answer is a report of the same function |
| Request | `63 F0 31 01 0F 0B <ecu> <length u16> <request>` |
| Answer | `F0 63 71 01 0F 0B <ecu> <length u16> <reply>` |
| Refused | `7F 31 …` in place of `71 01` |
| Time | about 260–270 ms a request |

Example: request `01 0C`, answer `… 12 00 04 41 0C 00 00` = 0 rpm. What to ask: [engine-gearbox.md](engine-gearbox.md).
