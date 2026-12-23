# BMW technical reference

What we learned about BMW's iDrive 6 cars while building ExtendedHUD, written for anyone who develops for these cars. Every page stands on its own: you don't need
ExtendedHUD or its source to use it. It covers interfaces and measurements only; it holds no BMW software, keys or passwords.

## Find it by part of the car

| Part of the car | Page | What is in it |
|---|---|---|
| Windscreen head-up display | [windscreen-hud.md](windscreen-hud.md) | drawing surfaces, colour pictures, palette, speed, how to avoid torn pictures |
| Instrument cluster | [instrument-cluster.md](instrument-cluster.md) | 6WB surface map, differences to 6WA and other cars |
| Head unit (NBT Evo) | [head-unit.md](head-unit.md) | the two computers, file system, missing tools, sleep and restart, pictures in the menu |
| iDrive menu and plugins | [idrive-plugins.md](idrive-plugins.md) | how a plugin is loaded, menu rules, updating safely |
| MOST bus | [most-bus.md](most-bus.md) | how to send, the display protocol byte by byte, limits, traps |
| Live car data (CDS) | [car-data.md](car-data.md) | revs, gear, driving mode, speed, GPS: names, values, rates |
| Engine and gearbox | [engine-gearbox.md](engine-gearbox.md) | diagnostic reads, the tunnel over MOST, B58 rev figures |
| M cars' displays | [m-displays.md](m-displays.md) | what the F80 and G80 M head-up displays show |
| Working method | [testing-methods.md](testing-methods.md) | emulator, replays, measuring delay, safety rules, mistakes worth avoiding |

## The reference car

Unless a line says otherwise, **[verified]** means this one car:

| | |
|---|---|
| Car | 2018 BMW 3 Series Gran Turismo, F34 340i, B58 engine, 8-speed automatic |
| Head unit | NBT Evo, iDrive 6, firmware `NBTevo_X20511I`, QNX 6.5.0, split into two computers |
| Cluster | 6WB (fully digital), with the factory head-up display |
| Measured | November and December 2026 |

One car is one sample. Another firmware, model or cluster can differ: check before you rely on a number.

## How sure is a fact?

| Tag | Meaning | Use it as |
|---|---|---|
| **[verified]** | seen or measured on the reference car | a fact, for that car |
| **[emulated]** | seen with the cluster's real firmware (Bosch BO03) running in an emulator. Parts of the graphics chip and the MOST link are imitated | a strong hint; says nothing about speed |
| **[static]** | read in a binary or in documentation, not run | a hint |
| **[reported]** | another project or owner reports it, on another car | a hint, with its source |
| **[inferred]** | our conclusion, not tested | a question to test |

## Adding to it

1. Put the fact on the page of the car part it belongs to. One place only; link to it from elsewhere.
2. Give the tag, and for a new car its model, year, head unit firmware and cluster type (6WA, 6WB).
3. For a measurement, say how it was done and under what load. A number without its conditions misleads.
4. Correct a wrong fact in place, and say what it used to say if others may have copied it.
5. Never replace a [verified] fact with a weaker one. If two cars differ, list both.
6. Leave out VINs, positions, passwords, and any BMW file or firmware.

## Before you touch a car

Read [testing-methods.md](testing-methods.md#safety) first. In short: only parked, read before you write, write nothing permanent until you know the way back, and only one program may
draw on the display at a time.

BMW and iDrive are trademarks of BMW AG. This is independent work, not connected with or approved by BMW.
