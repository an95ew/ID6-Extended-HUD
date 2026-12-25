# Release notes

Versions follow `MAJOR.MINOR.PATCH`: PATCH for fixes and small menu/text changes, MINOR for a new feature or a new setting,
MAJOR once the app is stable on more than one car. The version shows in iDrive under **ExtendedHUD → App information**
(`HUD_APP_VERSION` / `HUD_APP_RELEASED` in `native/src/hud/hud_app.h`). The camera list has its own date and is updated without
a release.

## Unreleased

**HUD value**
- One live value to the right of the gear: boost, AFR, intake air, coolant, oil or transmission temperature. Choose it under **Sport Bar → HUD value**; it is off by default, and off costs nothing.
- **Units**: metric (bar, °C, m) or imperial (psi, °F, ft).
- The speed-camera warning takes the value's place while it shows.
- With a value on, the revs can trail the engine by up to 0.04 s more (replay of real drives).

**Known limits of the HUD value**
- Driven on the reference car with boost: it followed a pull up to 1.0 bar. No value has been compared with another gauge yet.
- The first value takes about 6-8 s to appear after the first shift into D, once per start of the head unit.

**Sport Bar**
- Smaller pictures with the same look: the band trails the engine by about 0.2 s instead of 0.3 s (replay of real drives), with about a
  third less data on the MOST bus on a normal drive.
- No cream corner beside the gear after a gear change.

## 0.0.3 (2026-12-23)

**Sport Bar**
- New look: a colour rev band from 0 to 8,000 rpm in the style of BMW's current M cars, with the gear under it. It replaces the white
  12-segment bar and the number of revs.
- Shift lights above the band: yellow from 700 rpm before the Shift point, red from it, all red and flashing over the limit. The gear no
  longer blinks; the menu line now reads "Red lights from 6,400 RPM".

**Speed-camera warning**
- Drawn in colour beside the gear, in the same place with and without the band. The camera is red; tick **Orange camera warning** for orange.

**Known limits**
- The band trails the engine a little: about 0.25 s typically and 0.4 s when the head unit is busy (measured on the reference car).
- Driven on the reference car up to 2,900 rpm without errors; the shift lights are not yet checked on the road.
- The warning is not yet checked by driving past a camera.

## 0.0.2 (2026-11-21)

Fixes from the first drive with GPS logging and a code review. Installed and checked on the reference car.

**Speed-camera warning**
- The warning now ends when the GPS goes quiet (a tunnel). Before, the last position was repeated and the warning stayed at its
  last distance.
- No more warnings for cameras on a parallel road: a camera must be within 60 m of your line of travel to warn. Once shown, it
  stays through the car's one-second GPS jumps (up to ~77 m sideways). The camera nearest to your road wins.
- The heading direction from the car is now confirmed on a drive (counter-clockwise from the car, flipped in the plugin).
- Broken lines (`nan`, `inf`) in `cameras.txt` are skipped.

**Plugin**
- A very short iDrive session (off within ~35 s of start) no longer turns the car data off for good (no gear, revs or GPS
  afterwards).
- First start after install writes the settings file, so the HUD matches the menu (**Always show Sport Bar** was on in the
  menu but off on the HUD).

**Known limits**
- The warning itself (ahead, oncoming silent, parallel road ignored) is not yet checked by driving past a camera.

## 0.0.1 (2026-11-20)

First release. Installed and checked on the reference car (F34 340i, NBT Evo `NBTevo_X20511I`, 6WB cluster, factory HUD).

**Sport Bar**
- M-style sequential rev bar on the factory HUD, next to the factory speed: the bar fills from 0, gear on the left, RPM on the
  right. White on dim grey by day; the HUD tints it orange at night by itself.
- About 6 frames a second (pipelined MOST calls, ~160 ms a frame).
- Revs, gear and driving mode from the car data service (CDS). The gear shows in D/S/M only and is never estimated.
- Shown in Sport and Sport+, or in every mode with **Always show Sport Bar**.
- **Shift point** 6,200–6,600 rpm: past it the gear digit blinks at a fixed rate.

**Speed-camera warning**
- Camera icon, limit and a distance bar, from 300/500/800 m (**Warning distance**) before a fixed camera to 50 m past it.
  With the Sport Bar on, a camera badge next to the gear and the limit in place of the revs.
- Uses the car's own GPS position and heading. Warns only for cameras that watch your direction of travel, and clears when you
  turn away.
- Optional **Orange camera warning**.
- Camera list: Ukraine, 426 fixed cameras (Patrol Police list, directions from OpenStreetMap), data from 2026-11-19. A builder
  for other countries is included (`tools/cameras_build.py`; the United Kingdom from OpenStreetMap, not checked on a car).

**iDrive menu** (My Vehicle → ExtendedHUD)
- Main page: status line and three submenus: **Sport Bar**, **Speed Camera Warning**, **App information**. Options that need
  their parent ticked grey out.
- App information: `Version 0.0.1, released 2026-11-20` and `Speed cameras: UA-426-2026-11-19`.

**Known limits**
- The heading direction from CDS (counter-clockwise, flipped to clockwise in the plugin) is taken from BMW's Connected apps and
  not yet confirmed on a drive: if east/west cameras never warn, report it.
- 40 cameras that OpenStreetMap marks as watching both ways, and 8 with no known direction, warn in both directions.
- CarPlay turn-by-turn navigation is not in this release (branch `feature/nav`).
