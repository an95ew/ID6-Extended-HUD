# Windscreen head-up display (6WB cars)

The factory head-up display (HUD) of a car with the 6WB cluster can be drawn on from the head unit. The cluster computer renders it; you send it drawing calls over MOST. Tags and
reference car: [README](README.md). The call formats are in [most-bus.md](most-bus.md).

## In short

- Address: MOST function block `0x82`, **instance `0x02`**. (Instance `0x00` is the cluster's own navigation picture.) [verified]
- Two ways to draw: **polygons** with a small fixed palette, and **pictures** with real RGB colour. They show on *different* surfaces.
- A surface that accepts a call does not have to show it. "Accepted" and "visible" are two different things: look at the glass.
- The factory speed and speed-limit sign stay visible beside your drawing. [verified]

## Surfaces on `82/02`

A surface is addressed by its handle. It is only visible while its *frame* (a container) is visible too.

| Handle | Size | Frame | Polygons | Pictures |
|---|---|---|---|---|
| `31`/`32` | 120×72 | `23` | **visible** [verified] | accepted, not visible on another 6WB [reported] |
| `24`/`25` | 250×27 | `23` | not tested | **visible** [verified] |
| `39`/`40` | 250×31 | `38` | not tested | **visible** [verified] |
| `44`/`45` | 184×89 | `38` | not visible (with frame `23`) [verified] | **visible** [verified] |
| `19`/`20` | 250×116 | `16` | not visible (with frame `23`) [verified] | accepted, not visible: belongs to the older CIC layout [emulated] |
| `26`, `27` | text areas | – | – | text in the factory font [verified] |
| `33`/`34`, `37`, `46` | 120×72 | `23` | lie over `31`/`32` and wash them out: keep hidden [verified] | – |

- **Frame `23` (`0x17`) must be made visible once** for `31`/`32`, or nothing shows. No route guidance is needed. It stays visible after your program ends, until the display sleeps. [verified]
- Frames `23` and `38` can be visible at the same time. [verified]
- Stacking, top first: `25`, `24`, `40`, `39`, `45`, `44`. [emulated]
- `44`/`45` begin 66 px to the right of `39`/`40`. [emulated]
- Text areas: `26` (street) shows Latin and Cyrillic. `27` (distance) has a reduced character set: the Cyrillic "р" is missing. `27` also overlaps the top of `31`/`32`. [verified]

## Colour pictures

`ImageAddBitmap` (`0xC05`) shows true red, yellow, green, blue, white and orange. [verified] It is the only way we found to get red on this display.

| Property | Value | Tag |
|---|---|---|
| Pixels | `A B G R`, 8 bits each, run-length coded ([format](most-bus.md#pictures)) | [verified] |
| Transparency | alpha blends with the surfaces below; black is invisible on the glass | [emulated] |
| Largest call | 1,794 B accepted | [verified] |
| Whole surface | a new picture replaces everything on its surface; there is no patching | [emulated] |
| Smaller picture | type `0x81` carries its own width and height, so only the drawn part is sent | [verified] |
| Night | a picture probably keeps its colours while the factory digits turn orange (one photo of another car) | [inferred] |

### Rules for a picture without flaws

Break one of these and half-changed pictures flash up, some for only 0.04 s.

1. **One visible picture = one call.** The first part of a picture sent in parts goes straight into its surface, and any other redraw can show it half done. Send parts only while hidden. [emulated]
2. **What changes together belongs in one picture.** Two pictures sent one after the other appeared 70–100 ms apart, seen frame by frame in a 60 fps video. [verified]
3. **A moving picture always covers the same box** (same x, y, width, height). Otherwise the new pixels can show at the old place. [emulated]
4. **Never higher than the surface:** 27 rows on `24`/`25`, 31 on `39`/`40`, 89 on `44`/`45`. Rows below that follow one redraw later or are cut off. [emulated]
5. **Order the calls so the display is true after each one**, or draw hidden and show everything with the last call.
6. **Keep still parts out of moving pictures.** Put them on a surface above or below and send them once. Soft edges too: lay black with alpha over a flat-coloured moving bar.
   But never leave colour under an opaque part and count on it being covered: when a picture on `44` is replaced, a margin around it (3 rows above, 2 columns to the left)
   is redrawn without the surface on top, and stays so until the next change nearby. [emulated; seen on the reference car 2026-12-24]
7. **Swap two contents of one place with one call.** Lay the new one on **opaque black** (alpha 255) on the upper surface while it is hidden, then show it: the black covers the old one below. The way back: hide it. Without the black, both show at once. [emulated]

A redraw takes up to about 40 ms. [emulated]

With a factory route running (parked), the factory arrow and street stayed on the display while pictures were drawn on `24`/`25` (frame `23`) and `39`/`40`/`44`/`45` (frame `38`),
and after those surfaces were hidden and cleared. Frame `23` itself was never hidden. [verified]

## Palette of the polygons

Colour is a one-byte index, not RGB. It is a pen setting per surface and applies to what is added afterwards. [verified]

| Index | Looks like |
|---|---|
| `2`, `4`, `6` | white, like the factory speed |
| `3` | dim grey; almost invisible in daylight, reddish-orange at night |
| `5`, `8`, `11` | three shades of orange |
| `0`, `1`, `7`, `9`, `10`, `12`–`39` | accepted, nothing visible |

- **No red, yellow or blue** in `0`–`39`, in any driving mode (`0`–`23` were repeated in Sport and Sport+). `40` and up is untested. [verified]
- At night the display turns white towards orange by itself, so white against orange is a weak signal. Separate things by shape. [verified]

## Drawing with polygons

- Draw on the hidden one of the pair, then swap: remove all → fill colour → polygons → `SetVisibility(new, 1)` → `SwitchVisibility(old, new)`. [verified]
- Concave polygons fill cleanly; 58 points (238 B) in one call are fine, 99 is the format's limit. [verified] / [static]
- **Edges are drawn too.** A zero-width bridge between two shapes shows as a thin line. Merge only shapes that touch. [verified]
- **Don't stack polygons in one surface.** One laid over another did not show. Split the shapes so they only touch. [verified]
- Avoid outlines (`0x218`, `0x219`); use thin filled polygons. Line colour `0` is refused with an answer that names no handle ([trap](most-bus.md#traps)). [verified]

## Speed

| What | Measured | Tag |
|---|---|---|
| Answer to a picture | **about 40 ms + its bytes at 7.7 KB/s**, one after another | [verified], parked |
| Answer to a show or hide call | about 250 ms | [verified] |
| Answer to a polygon frame | about 250 ms, with 3 or 32 calls waiting | [verified] |
| Answers while driving, pictures of 0.1–0.9 KB | median 185–245 ms, 90 % within 400–520 ms, worst 1.1 s | [verified], three drives |
| Polygon frames | up to 6.2 a second (12 calls or fewer a frame, two frames overlapping, 32 calls waiting) | [verified] |
| Small pictures | 7.7, 8.2, 8.1 a second with 2, 3, 5 under way: **more than 3 adds nothing** | [verified], parked |

What follows from it:

- **Bytes are delay.** Halving a picture is worth more than sending more pictures.
- **A queue is delay.** While driving the car is slower than when parked, and every waiting picture shows old data. Keep at most 2 under way, and send the second only if the first is not late.
- A frame rate says nothing about delay. Measure both ([how](testing-methods.md#measuring-delay)).
- An answer means the cluster took the call. When the light changes on the glass is not measured yet.
- About 7.7 KB/s is all there is, and the rest of the car uses the same bus. We hold ourselves to 6 KB/s.

Example, a rev band on real drives: pictures of about 650 B with revs smoothed and 3 under way trailed the engine by about 0.47 s (the driver said "about 0.5"). Raw revs and at most 2
under way gave about 0.3 s, which the driver confirmed as shorter. Smaller pictures (about 370 B) give about 0.22 s in the replay; with next to no bytes about 0.15 s is left. [inferred, replays]

## State that stays behind

Visibility and pen settings live in the cluster **until it sleeps**. They survive your program and an iDrive restart. [verified] So:

- hide again every surface a test has shown, also after a crash;
- if a picture looks washed out or cut, look for a forgotten visible surface (`33`, `34`, `37`, `46`) before you change the drawing.

## Not known yet

- The time from answer to light on the glass (needs 240 fps video).
- Whether pictures keep their colour at night on this car.
- Whether soft edges with alpha look on the glass as in the emulator.
- Palette `40`–`255`; hiding frame `23`.
