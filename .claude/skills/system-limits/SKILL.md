---
name: system-limits
description: Budget check before making ExtendedHUD draw more often, send more calls, read more car data or add a feature that shares the MOST bus / head unit (finer RPM steps, higher frame rate, new CDS names, new OBD reads, a second picture). Gives the measured hardware and software limits of the NBT Evo + 6WB HUD path, a desk replay that prices a change in frames, calls and bytes per second from a real car trace, and the car checks that prove the change does not hurt the factory functions or other apps.
---

# System limits: price a change before you build it

Answer three questions, in order, with numbers. Mark each **[car]** / **[static]** / **[inferred]** (as in `.claude/rules/car-headunit.md`, which stays the authority; update it when a check here learns something).

1. **Does the source even have it?** (data rate and resolution)
2. **Can the display show it?** (pixels, frame rate, latency)
3. **What does it cost everyone else?** (MOST pipe, head-unit CPU, the factory functions and other apps)

## The limits we know

| Link | Limit | Tag |
|---|---|---|
| CDS `engine.RPMSpeed` | integer rpm (1 rpm), **~10 Hz** (dt median 101 ms at interval 50), only on change | [car] run 9 |
| CDS GPS (`GPSPosition`, `GPSExtendedInfo`) | 1 Hz | [car] run 9 |
| OBD over the MOST tunnel | ~260 ms a request | [car] run 5 |
| HUD call answer | polygon frames, show/hide: **~250 ms per call whatever the window**; answers of a frame come together. Pictures: ~40 ms + bytes / 7.7 KB/s, one after another | [car] runs 6, 10, 11 |
| Calls in flight | window 32 proven (0 errors); the factory uses 3 | [car] run 6 W5 |
| Frames | two buffers (31/32) + `--pipeline` = two frames overlap → **ceiling ~161 ms = 6.2 fps** (5.5 fps seen in run 7). More needs a third buffer image | [car] run 6/7 |
| Batch | ≤ 48 calls, polygon ≤ 58 points / 238 B proven | [static] / [car] run 7 |
| Latency (sample → picture) | CDS ≤ 100 ms + easing τ 45 ms + ~250 ms answer ≈ **0.3–0.4 s**; finer steps or more fps do **not** shorten it | [car] run 9 lag 310 ms |
| Sport Bar pixels | 120×72, 12 fields ≈ 7.2 px each: **116 rpm/px** (0–5000), **46 rpm/px** (5000–7000). Bar motion finer than that cannot show | [static] hud_geom_split |
| Unknown | MOST control-channel headroom, `DSYSMOSTServer` / hu-omap CPU under our load, the factory's own 82/xx traffic share | — |

Today's build on the run-9 drive (replay below): **2.8 frames/s, 30 calls/s, ~1.3 KB/s**. The heaviest load ever proven clean on the car: run 6 W5, 6.2 fps with ≤ 12-call frames ≈ **75 calls/s**.

## Desk: price the change (replay)

`load_replay.c` (this folder) runs the real `hud_strip` + `hud_sender` code over a recorded CDS trace with a simulated HUD.

```sh
S=<scratchpad>; mkdir -p $S/lr
python3 - > $S/lr/trace.txt <<'EOF'
import re
for l in open('.claude/stories/speed-cameras/car-run-9/logs/hud-cds.log', errors='replace'):
    m = re.match(r'(\d+) update engine.RPMSpeed = \{"RPMSpeed":(-?[\d.]+)\}', l)
    if m: print(m.group(1), m.group(2))
EOF
cc -O2 -std=c99 -D_POSIX_C_SOURCE=200809L -Inative/src/hud -o $S/lr/lr .claude/skills/system-limits/load_replay.c \
  native/src/hud/hud_strip.c native/src/hud/hud_proto.c native/src/hud/hud_sender.c native/src/hud/hud_cam.c -lm
$S/lr/lr 50 250 $S/lr/trace.txt        # today
$S/lr/lr 10 250 $S/lr/trace.txt 15     # candidate: STEP RTT TRACE [HYST]
```

For smoothness use `depth_model.c` (same build line, plus `native/src/hud/hud_cam.c hud_proto.c`; no sender): `DEPTH RTT TRACE [DT]` gives fps
while the revs move and how far the picture trails them. Run 9: depth 2 → 8.4 fps / 236 rpm behind; depth 4 → 15.7 / 228; RTT 100 → 138 rpm.
Frames in flight buy motion fps; only the answer time buys delay. **Answered ≠ visible:** measure the real delay with 240 fps video
(HUD + cluster needle) before trusting either model.

Calibration: the replay's 2.8 frames/s matches run 9's 2171 batches within ~15 %. For a change the harness doesn't model (new scene, more calls a frame), add it to the harness the same way, don't guess.

**Colour pictures** (M band, `hud_band.c`): use `band_replay.c` (same build line plus `hud_band.c`): `band_replay RTT TRACE [PART]`. Run 9's
drive, 2026-12-22:

| | Sport Bar | M band, whole pictures | M band now (artwork and fill apart) |
|---|---|---|---|
| Run 9's drive | 2.8 frames/s, 1.3 KB/s | 2.6/s, 11.5 KB/s | **2.7/s, 3.5 KB/s, 3.4 calls/s** |
| Its worst second | – | 32.6 KB | **13.8 KB** |
| Hard drive through the gears (model) | – | – | **6.0/s, 8.8 KB/s**; worst second 20 KB |
| Non-stop pull (emulator) | 6.5 KB/s | 21 KB/s | **10.4 KB/s** |
| Drawing one picture (Mac) | – | 7.8 ms | **~0.1 ms** |

What made it light: a new picture replaces the whole surface, so still artwork sits on one surface of a pair and the moving part on the other.

The band's current look (one call a picture, 2026-12-23), replayed at 6 KB/s, levels 1 / 2 / 3: run 9's drive 2.5 / 2.8 / 2.9 pictures/s and 1.6 / 1.8 / 1.9 KB/s; a hard
drive through the gears 6.0 / 8.7 / 9.0 pictures/s, 3.6 / 5.1 / 5.5 KB/s, at most 27 calls in a second.

The band is held to 6 KB/s (`HUD_BAND_BYTES_PER_S`): the test vehicle takes queued pictures one after another at **~7.7 KB/s** **[verified, run 10]**, and a
longer queue runs into the 1.5 s answer timeout. Don't raise it. The table above was replayed at the earlier 10 KB/s limit. Measured non-stop pull at 6 KB/s: band 2.5 pictures/s, 5.9 KB/s,
3.4 % CPU; Sport Bar (window 32) 5.2/s, 2.6 KB/s, 1.7 % CPU. Bytes, not calls, are what pictures cost.

**Smoothness levels** (`--smooth`, 2026-12-23, `band_replay` with cut pictures over the measured link):

| | Level 1 (2 under way) | Level 2 (3) | Level 3 (5) |
|---|---|---|---|
| Run 9's drive | 2.3/s, 2.5 KB/s | 2.6/s, 2.7 KB/s | 2.6/s, 2.8 KB/s (worst second 8.0 KB) |
| Non-stop pull | 4.6/s, 4.4 KB/s | 5.6/s, 5.3 KB/s | 5.8/s, 5.4 KB/s (worst second 8.9 KB) |
| **On the vehicle**, parked, simulated pull, 30 s | 7.7/s, 4.7 KB/s, 6.9 % CPU | 8.2/s, 5.2 KB/s, 7.6 % | 8.1/s, 5.2 KB/s, 7.6 % |

On the vehicle the process with the MOST server (`HUJacintoStage1`) took ~2.7 % CPU at rest and ~5.7 % while the band drew. Level 1 is the default since the first drive.

**The live value** (2026-12-24, `band_replay RTT TRACE 0 1 VALUE`, a read every 260 ms, level 1), at 40 ms + bytes and at a slower 100 / 250 ms:

| | off | boost in bar | boost in psi |
|---|---|---|---|
| Run 9's drive | 2.9 pictures/s, 1.3 KB/s | 5.5/s, 2.8 KB/s | 5.9/s, 2.2 KB/s |
| Hard drive through the gears | 9.9/s, 5.5 KB/s | 10.3/s, 5.8 KB/s | 11.2/s, 5.7 KB/s |
| Age of the revs when they appear, hard drive | 143 / 186 / 370 ms | 150 / 224 / 385 ms | 149 / 223 / 379 ms |
| Age of the value when it appears, hard drive | – | 437 / 513 / 716 ms | 406 / 485 / 688 ms |

The owner accepted up to +0.04 s on the revs (2026-12-24); the menu says it where the value is turned on, so correct that text if a change moves it. **Off must cost nothing** (owner): replayed against the release on the same raw revs,
pictures, calls and bytes a second are the same, and the collector opened no connection in 20 s. Tried and dropped: the bar's cuts in the still artwork (367 B a picture on average instead of 478) hide the red tip at every 1000.
With a read every 100 ms (READ 100; the car answered in ~78 ms, 2026-12-24, parked): boost 180-240 ms fresher (hard drive 256 / 320 / 477 ms in bar), at most 3.4 KB/s on run 9's drive, hard drive unchanged. The revs are 5-45 ms later
than without a value over both drives, both units and all three link speeds (3-46 ms with a read every 260 ms).
Errors and timeouts 0 in all. Reads through the tunnel: ~4 a second for boost and AFR at 260 ms an answer, up to ~10 at 78 ms, 1 for temperatures, none without a value, with the bar hidden or the engine off (before: revs all the time).
Emulated 6WB, 8 to 9 checked runs: 0 pictures with a flaw.
**On the vehicle** (run 15, 2026-12-25, parked, simulated pull and value, level 1): boost in bar 8.6 pictures/s, 5.5 KB/s, 9.2 % CPU, against 7.7/s, 4.7 KB/s, 6.9 % without the value (run 11). psi 5.2 KB/s, 8.7 %;
coolant 5.4 KB/s, 9.2 %; with a factory route 5.6 KB/s, 9.0 %. Errors and timeouts 0. The delay and the engine reads together with the drawing are not yet measured on the car.

The revs arrive ~10 times a second, so more than 10 pictures a second would be invented motion. While a call has waited over 120 ms the revs pause (`HUD_BAND_HOLD_MS`).

**Delay** (first drive with the band, 2026-12-23; timed calls of runs 10 and 11): a picture is answered after **~40 ms + bytes / 7.7 KB/s**, one after another; show/hide calls take ~250 ms. While driving
the car is slower: median 185 ms, 90 % within 460 ms, 1.1 s at worst. A model with a random extra wait (mean 60 ms) matches that and gave a delay of 460 ms for level 2 with eased revs, where the driver
saw ~0.5 s; with raw revs, 2 under way and the 120 ms pause it gives ~290 ms at the same pictures/s and bytes/s. With the smaller pictures (soft edges in the artwork, bend 367 B on average instead of 651; since 2026-12-24 ~450 B, ~10 ms more, see HUD-DESIGN rule 5) the same replay
gives ~220 ms on a normal drive and ~335 ms in a hard pull (before ~290 and ~385). The floor, with almost no bytes, is ~150 ms. **Bytes are delay, and a queue is delay**: check the delay, not only pictures/s, before allowing more under way.
The worker ends every drawing run with `[hud] load: … % of one core, … B/s`: read it on the car, not on the Mac.

**Rules of thumb:** stay under **~75 calls/s** and **6 fps** (proven); a change that keeps the pipe saturated while cruising (not only during a pull) is a new load class and needs the car check. Rerun with RTT 200 and 300 to see the sensitivity.

## Car: prove it doesn't hurt anything (skill `car-run`, bounded, parked first)

Before / during / after, same conditions (engine running, idle and a held 2–3k), 2 min each:

1. **Our pipe:** worker stats line in omap `/tmp/hud-sportbar.log`: errors, timeouts, strays must stay 0; `batch` and `lag` near 250–350 ms. Rising lag = saturated.
2. **Data sources unchanged:** `dt` of `engine.RPMSpeed` in `/tmp/hud-cds.log` still ~100 ms; GPS still 1 Hz.
3. **Head unit CPU:** `pidin -F "%a %N %J %H" | grep -E 'hud|DSYSMOST|HmiMain'` on both nodes (`on -f hu-omap ...`), twice 10 s apart; compare the run-time column. (`hogs` may be missing on this trimmed userland: check `ls /usr/bin/hogs /bin/hogs` first and record the result in the rules.)
4. **Factory functions (owner, one look each):** factory HUD speed and media pop-up, KOMBI nav arrow during a route, CarPlay audio and map (no stutter), iDrive menu speed, ShiftDeck / other plugins still update.
5. Any regression: stop the worker (`$T abort`), note it in the run README, and the change does not ship.

Write the numbers into the story's README and the distilled limits into `.claude/rules/car-headunit.md`.
