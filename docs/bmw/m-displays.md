# M cars' displays: what BMW shows

Useful when you design a sporty view. From documents and films, not from the reference car.

## F80 M3, F82 M4

[reported: BMW training document ST1402, owner's manual]

- The head-up display has an **M view**: shift lights, a rev band, the gear, the speed, speed-limit information. No rev number is listed.
- It is switched on with an M button or in the display's menu.
- Shift lights: yellow fields one after another ("the upcoming shift moment"), then red (shift now). At the limit the whole display flashes and fuel is cut. With the head-up display on they show only there, and only in M view.
- The cluster is based on the F3x "high" version, with real dials, and is on MOST only with option 6WA. It is not the 6WB, so drawing code for a 6WB does not fit it as it is.

## G80 M3

[reported: BMW M's film "How-To. Configuring the BMW M Head-up Display", read frame by frame; a produced film may be retouched]

- White rail with notches. Below it a cream bar, cut at every 1,000, with a narrow red tip. **Bar and gear never change colour.**
- Fixed marks: thin yellow around 7, thin red to 8. The gear stands above a thin line, the speed below it.
- Shift lights: a separate row of slanted fields above the rail, only near the shift point, six yellow and then three red, unlit ones as thin outlines. In the film: first yellow at about 5,700 rpm, sixth at 6,000, first red at 6,300, all at 6,600. Then the row flashes red, about 0.16 s on and 0.16 s off.
- The tip moves in every frame of the film (25 a second). The speed changes about twice a second.

## What an own app can reach

BMW's display is assumed to draw this itself from the car's bus. [inferred] An app on the head unit sends pictures over MOST and gets about 8 a second, some tenths of a second late
([speed](windscreen-hud.md#speed)). It looks closer to the original through less delay and evenly timed pictures, not through finer steps of the revs.
