# Working method: test without breaking a car

## Safety

1. **Parked, in P.** Never try something new while driving.
2. **Read first.** Asking for sizes or reading files changes nothing.
3. **Use memory, not storage.** Run tests from `/tmp`: it is gone after the car sleeps.
4. **Know the way back before you write.** Copy the old file, note its hash, have the restore command ready.
5. **One sender.** Switch off every other display app first.
6. **Stop at the first oddity.** End your program and read the raw log before you try again.
7. No coding, no writing to control units, no restarts by software just to test a display.

If a picture gets stuck, go from mild to strong: stop your program (it should clear what it drew) → let the car lock and sleep, a few minutes → hold the volume knob for about 30 s (restarts iDrive, not the cluster).
The first is [verified]. The second clears `/tmp` and the terminal's state.

## Emulator

[bimmulator](https://github.com/agent00jackson/bimmulator), a modified QEMU, runs the real 6WB cluster firmware, windscreen display included. You need the firmware files yourself. MOST messages don't
reach the cluster in it as published; we hand ours to the firmware's own receive function through shared memory, with the car's measured timing added.

| It can tell you | It can't tell you |
|---|---|
| which surface shows a picture, stacking, blending | how fast the real car is |
| what is on the display *between* two calls | how a colour looks on the glass |
| whether the format is accepted | what polygons look like (that drawing unit is not emulated) |

Its colour surfaces were right: all three pairs that showed pictures there also did on the car. [verified]

**Look for half-changed pictures by machine.** Take several hundred screenshots a second while the display changes, and check rules such as "the lights and the bar belong to the same revs". Then feed the check
a deliberately broken version. A check you have never seen fail proves nothing.

## Measuring delay

- Record a real drive: time, revs, and when each picture was sent and answered.
- Replay it on the laptop with the car's timing: 40 ms + bytes at 7.7 KB/s, plus a random extra wait (60 ms on average matches our drives). Then compare what is shown with the true revs at the same moment.
- Delay = the time shift at which both curves fit best. Take several random runs and average them.
- Measure how old *the shown value* is. Our first log took the answer of an earlier picture and reported 0.1 s where the driver saw 0.5 s. **If the driver and your number disagree, suspect the number.**
- For the final proof, film display and cluster together at 240 frames a second.

## Watching the load

The head unit and the bus belong to the whole car. For each change compare: bytes and calls a second, errors and timeouts (must be 0), CPU of your program and of `HUJacintoStage1`, and whether revs still arrive every
0.1 s. Then check by hand: music, menu, factory speed.

## Mistakes that cost us time

| We thought | It was |
|---|---|
| Outside programs may not draw | our sender ignored answer type `D` |
| This display can't show red | only the polygon palette can't; pictures can |
| Handles `44`/`45` are dead | we had tried polygons and the wrong frame |
| A call always takes 250 ms | that holds for show/hide and polygon frames; a picture takes 40 ms plus its bytes |
| More calls under way = smoother | more than 3 only makes a queue, and the queue is delay |
| Smoothing the revs looks better | it added about 80 ms |
| The car is moving, GPS says so | GPS was wrong; the gear said P |
| The drawing is at fault for a shaded edge | an earlier test had left another surface visible |

## Projects to learn from

[iDriveDeck](https://github.com/inotbarnacle/iDriveDeck) and ID6 apps · [JayJay3071/nbt-android-auto](https://github.com/JayJay3071/nbt-android-auto) (6WB protocol) · [st1ng/nbtevo-carplay-advanced](https://github.com/st1ng/nbtevo-carplay-advanced)
(6WA, MINI) · [BimmerGestalt/AAIdrive](https://github.com/BimmerGestalt/AAIdrive) (CDS names) · [bimmulator](https://github.com/agent00jackson/bimmulator). Check their licences before you use code.
