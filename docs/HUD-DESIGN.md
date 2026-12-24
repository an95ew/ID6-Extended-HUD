# HUD Design Specification (NBT Evo / 6WB Factory HUD)

Hardware constraints, palette rules, throughput characteristics, and Sport Bar visual design for ExtendedHUD. New HUD layouts or visual changes should conform to these specifications.

Evidence tags:
- **`[verified]`** — observed on the reference vehicle (2018 BMW F34 340i, B58, 8-speed automatic; NBT Evo iDrive 6, `NBTevo_X20511I`, split-node; 6WB cluster + factory windscreen HUD)
- **`[static]`** — derived from firmware inspection or protocol documentation
- **`[inferred]`** — deduced from related behavior, pending direct hardware confirmation

## Canvas

| Property | Specification | Tag |
|---|---|---|
| Target terminal | MOST `0x82/02` (factory HUD), image handle pair **`31`/`32`**, **`120×72`**, double-buffered via `SwitchVisibility` | `[verified]` |
| Container activation | `SetVisibility(0x17, 1)` on `82/02` once; persists until the HUD/KOMBI enters sleep | `[verified]` |
| Placement | Right of the factory speed readout; factory speed and speed-limit sign remain untouched | `[verified]` |
| Factory text areas | `0x1A` (street) and `0x1B` (distance) render in the factory font **above** the graphic buffer; `0x1B` overlaps its top edge | `[verified]` |
| Other image handles | `19`/`20` and `44`/`45` accept polygons without visible output (pictures: see "Colour Pictures"); `33`/`34`, `37`, and `46` overlap `31`/`32` (producing a washed-out/cropped overlay artifact) and must remain hidden | `[verified]` |

## Palette

Fill colors are 1-byte palette indices (not RGB), stored as per-image pen state.

| Index | Visual Appearance | Tag |
|---|---|---|
| **`3`** | Dim grey; subtle in bright daylight, tints reddish-orange at night | `[verified]` |
| **`4`** | White, matching the factory speed readout; tints orange at night | `[verified]` |
| `2`, `6` | White | `[verified]` |
| `5`, `8`, `11` | Orange shades (used optionally for speed-camera warnings; not used for Sport Bar) | `[verified]` |
| `0`, `1`, `7`, `9`, `10`, `12–39` | Accepted by terminal, render nothing | `[verified]` |

The 6WB HUD palette provides no red, yellow, or blue. The Sport Bar's zones are therefore differentiated by **geometry** rather than color. `ImageSetLineColor` (`0x218`) with index `0` is rejected, and stroked outlines are unreliable on hardware, so all elements are rendered as filled polygons.

## Colour Pictures (`ImageAddBitmap 0xC05`)

The palette limits polygons only. `ImageAddBitmap` carries a run-length coded picture whose pixels have their own RGB colour. Shown on the reference vehicle since 2026-12-23. The general format, surfaces and timing, for any project, are in [bmw/windscreen-hud.md](bmw/windscreen-hud.md); this section is what ExtendedHUD does with them.

| Property | Specification | Tag |
|---|---|---|
| Surfaces on `82/02` | `24`/`25` (250×27) in frame `23`; `39`/`40` (250×31) and `44`/`45` (184×89) in frame `38`. `19`/`20` in frame `16` accept a picture but stay invisible (`[static]`) | `[verified]` |
| Encoding | Header `x, y, type 1, part, parts, 1`, then RLE32 pixels `A B G R`, zero-padded to 8 bytes; long pictures go out in parts | `[verified]` |
| Size of one call | Up to 1,800 B as built (`--part-bytes N` for less); 1,794 B taken by the vehicle | `[verified]` |
| Rate | One after another, ~40 ms + bytes at 7.7 KB/s each; 7.7–8.3 small pictures/s sustained | `[verified]` |

**M band (`--scene band`, `hud_band.c`)**: a colour rev band in the look of the current BMW M cars' HUD. White rail with notches, a cream fill with a red tip that never changes colour, a 3 px yellow and red zone line in the bar's own track that stays on top of the fill at any revs (the fill leaves its rows free), a white gear. The warning is a row of nine slanted fields above the rail: six yellow from 700 rpm before the shift point, three red from it, all red and flashing (200 ms on, off) over the limit. No driving mode. Right of the gear, as high as the gear, comes the speed-camera warning: camera (red, or orange with `cam_orange=1`), limit ring, and a distance bar that shrinks; it also shows alone when the band is off. The app starts the worker with it since 0.0.3.

Its pictures follow five rules, learned on the emulated firmware (run parked on the vehicle without errors, seen flawless by eye; not checked frame by frame there), so that no frame shows a part of a change:

1. **One picture, one call.** The first part of a picture is written into its surface at once, and any other redraw can show it. Only the still artwork goes out in parts, before the HUD opens.
2. **A moving picture always fills the same box** (type `0x81`, width and height in front of the pixels) and **is no higher than its surface**: 27 rows on `24`/`25`, 31 on `39`/`40`, 89 on `44`/`45`. Rows below that change one redraw later.
3. **The order of the calls keeps the picture true after each of them.** The bend (`45`) moves below 2000 rpm, the straight part (`39`, on top) above it and also covers the bend's resting tip, so the bar is always one call. The lights are in the same picture as the straight part: as two pictures they were 70–100 ms apart on the vehicle at a gear change (60 fps video, 2026-12-23).
4. **Nothing that stands still is in a moving picture.** The soft edges of the bar's track are black with alpha in the artwork on top, sent once; the moving pictures are flat colours. A bend picture is ~450 B on average (was 651), a straight one 480 B (was 530), which is about 0.07 s less delay on a normal drive (estimated from the bytes). Compared with the version before on the emulated firmware at 25 rev positions the band differs in at most one pixel by more than 16 of 255; the right edge of the last lit shift light became as bright as the others'.
5. **A moving picture is true without the artwork over it.** Never put a colour under an opaque part of the artwork because "it is hidden". When the gear is redrawn, the terminal also redraws 3 rows above it and 2 columns left of it without the artwork, until the next picture. A version that filled hidden pixels with cream showed a cream corner at the gear after every gear change (drive of 2026-12-24, same place on the emulated firmware).

The camera and its sign go out in parts while hidden, are shown with one call, then the distance bar follows; on the way out the bar goes first.

Surfaces: `40` artwork, `39` lights and straight part, `45` bend, `44` gear, `25` camera and sign, `24` distance bar (own frame `23`). Load (replay): 1.1–1.5 KB/s on a normal drive, up to 5.8 KB/s in a hard one, held to 6 KB/s on average (the vehicle takes about 7.7 KB/s) and 10 pictures/s, because the head unit and the MOST bus are shared with every other function of the car. `--smooth 1|2|3` lets 2, 3 or 5 pictures be under way at once; look and budget stay the same; without the option it is level 1, which the app uses: on the first drive level 2 trailed the engine by about 0.5 s (driver, and a replay of the drive), because waiting pictures queued. Parked on the vehicle the levels gave 7.7, 8.2 and 8.1 pictures/s at 4.7, 5.2 and 5.2 KB/s, without errors.

## Throughput and Protocol Limits

| Metric | Specification | Tag |
|---|---|---|
| Per-call latency | ~250 ms round-trip to reply for polygon frames and show/hide calls, independent of in-flight window (`3..32`); pictures: see above | `[verified]` |
| Frame throughput | ≤ 12 calls per frame, pipelined (`--pipeline`), window `32`: **~160 ms (~6 fps)** vs. 1.5–2 s unpipelined | `[verified]` |
| Batch limits | Maximum **48 calls** per batch; 1.5 s per-call timeout; 5 s batch deadline | `[static]` |
| Polygons | Up to 99 points supported (51-point / 198 B polygons verified); the terminal strokes polygon edges too, so merge only contiguous shapes that touch | `[verified]` |
| Shift blink | Gear digit toggles once per rendered frame past the Shift point (~3 Hz at 6 fps) | `[verified]` |

**Design guideline:** Every frame performs `ImageRemoveAllItems`, sets at most one fill pen per color, merges contiguous bar segments per color, draws each digit as a single polygon, and finishes with `SetVisibility` + `SwitchVisibility`. Keep frames at or below ~12 calls to sustain ~6 fps. Concave polygons fill cleanly without tessellation `[verified]`.

## Sport Bar Layout (`--layout split`)

The Sport Bar of releases up to 0.0.2, still in the worker, uses the split layout across the 120×72 canvas:

- **RPM zones (12 slanted segments):**
  - 6 low segments: `0–5,000` RPM (starting at 0 so idle illuminates part of the first segment)
  - 3 medium-height segments: `5,000–6,000` RPM
  - 3 tallest segments: `6,000–7,000` RPM
  - Default scale top is `7,000` RPM (matching the B58 soft limiter; fuel cut is `7,200` RPM). The zone boundaries track `shift_rpm - 2000` and `shift_rpm - 1000`. The numeric RPM readout continues tracking above the bar maximum.
- **Fill styling:** The complete 12-segment track renders in dim grey (`3`), while active segments up to the current RPM fill in white (`4`) matching the factory speed readout. At `shift_rpm`, all segments are lit; past `blink_rpm` (`6,200–6,600` RPM, default `6,400`), only the gear digit blinks.
- **Lower row:** Gear indicator aligned to the left edge of the bar (shown in D/S/M only; hidden in P/N/R) and numeric RPM aligned to the right edge (rounded to the nearest 50 RPM, 4/5 of gear height), both in white (`4`).
- **Single-polygon digits:** Each digit is encoded as a single polygon on a 3×5 grid; enclosed counters (`0`, `6`, `8`, `9`) use horizontal keyhole bridges so each digit requires only one MOST call. Redraws occur only when the visual state key (active segments, peak, gear, readout, or blink phase) changes.
- **Worker arguments of 0.0.2** (0.0.3 starts `--draw-live --scene band --smooth 1 --most-inst 2 --udp-port 42873 --pipeline`):
  ```text
  --draw-live --layout split --flash-ms 0 --palette 3,4,3,4,3,4,4 --shift-colour 4 --backs fill --most-inst 2 --handles 31,32 --canvas 120x72 --container 23 --udp-port 42873 --pipeline
  ```

Implementation: `native/src/hud/hud_strip.c` (`hud_geom_split`, `hud_digit_poly`), unit tests in `native/tests/test_hud.c` (`test_split`), and desk HTML previewer in `native/tools/hud_preview.py`.
