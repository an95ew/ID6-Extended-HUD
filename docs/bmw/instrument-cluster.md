# Instrument cluster (KOMBI)

The navigation picture in the cluster and the windscreen display are two instances of the same drawing terminal. Tags and reference car: [README](README.md).

- `82/00` = navigation picture in the cluster. `82/02` = windscreen display. Both answer at MOST device `0x0101`. [verified]
- In the cluster, drawing on `31`/`32` needs neither a route nor a frame made visible first. [verified]
- Colours seen on `82/00` equal those of the windscreen display ([palette](windscreen-hud.md#palette-of-the-polygons)); indices `0`–`31` tested. [verified]

## Surface map of the 6WB

Every handle from 1 to 64 was asked for its size with `ImageGetSize` on both instances. [verified] Width × height; "–" is 0×0. All others up to 64 are 0×0 on both.

| Handle | Cluster `82/00` | Windscreen `82/02` | | Handle | Cluster `82/00` | Windscreen `82/02` |
|---|---|---|---|---|---|---|
| 1 | 326×326 | 252×116 | | 23 | 309×330 | 250×116 (frame) |
| 2 | 303×41 | 250×27 | | 24, 25 | 305×44 | 250×27 |
| 3 | 146×39 | 65×23 | | 29, 30 | 145×44 | 120×77 |
| 4 | 60×34 | 33×24 | | 31, 32 | 221×158 | 120×72 |
| 5–8 | 126×126 | 126×77 / 120×77 | | 33, 34 | 221×158 | 120×72 |
| 9, 10 | 226×34 | 184×17 | | 35, 36 | 283×40 | 184×17 |
| 11 | 160×117 | 146×77 | | 37 | 221×158 | 120×72 |
| 12 | 73×25 | 62×20 | | 38 | – | 256×116 (frame) |
| 13 | 37×23 | 33×24 | | 39, 40 | – | 250×31 |
| 14, 15 | 116×116 | 126×77 | | 44, 45 | – | 184×89 |
| 16 | – | 252×116 (frame) | | 46 | – | 120×72 |
| 17, 18 | – | 65×23 / 33×24 | | 47–52 | 412×329 | – |
| 19, 20 | – | 250×116 | | 53 | 28×113 | 14×54 |
| 21 | – | 14×54 | | 54 | – | 14×54 |
| 22 | 14×82 | 14×54 | | 55 | 28×113 | – |

The text areas `26`–`28` report 0×0 although text on `26` and `27` shows. A size of 0×0 does not prove a handle useless. [verified]

What the factory navigation uses them for, on another 6WB car [reported: JayJay3071/nbt-android-auto]: 23 container, 24/25 road-sign row (pictures), 26–28 texts, 31/32 and 33/34 drawing
pairs (31/32 in perspective), 35/36 lane row, 37 position arrow, 53 distance bar.

### The micro map between the dials

Handles `47`–`52` and `55` belong to a factory layer called micro map. It exists on `82/00` only.

- `47` frame, `48`/`49` map (two buffers), `50`/`51` arrow, `52` position, `55` distance bar. [static]
- It takes polygons only; a picture sent with `0xC05` is ignored. [static] Use polygon kind 3 for colours. [reported: st1ng, HMIEmu]
- The firmware raises an exception above 3000 stored items or 100 points in one polygon. [static]
- To show it: `SetVisibility` on `47` and `48`; no route needed. It sits at x 434–845, y 93–421 of the 1280×480 display, centred, and lies over the edges of the dials. [emulated]
- Drawing into the hidden buffer and swapping with `SwitchVisibility` showed only whole pictures. [emulated]
- Making frame `23` visible paints a background over the lower part of the micro map, so the road-sign strip `24`/`25` and the map don't go together. [emulated]
- Not yet drawn on the reference car.
- Full-colour pictures (`0xC05`) show on `24`/`25` only: sent to every handle from 1 to 64, no other one drew anything. [emulated]
- **Never send a picture larger than its handle.** A 300×200 picture on `24` spilled out of the strip and then hung the cluster firmware. [emulated]

## Other clusters

| Car | What differs | Tag |
|---|---|---|
| 6WA, F20/F30/F80 | handles 1 frame, 2 street, 3 distance, 4 unit, 5/6 picture pair | [reported: st1ng, NBT-AAD profile] |
| 6WA | pictures on `19`/`20` in frame `16`, instance `82/00`; the windscreen display mirrors the cluster. 16-bit pixels, segments of at most 438 B ([format](most-bus.md#pictures)) | [reported: iDriveDeck] |
| 6WA | drawing one picture takes the cluster about 0.3–0.7 s | [reported: iDriveDeck, ronpyvn] |
| MINI F54 | only part of the 6WA picture area is visible; other palette: `0 4 6 7` white, `2 5 11`–`31` orange, `3 8` grey | [reported: st1ng] |
| F15 (Bosch) | handles 21/22, 286×150 | [reported: iDriveDeck] |

So handles, sizes and palette from one cluster type must not be reused on another. Ask for the sizes first (`ImageGetSize` changes nothing), then draw a test grid, then look.

## Firmware

A 6WB runs Bosch firmware; the version we ran in the emulator is BO03. We have not checked which version the reference car has.
