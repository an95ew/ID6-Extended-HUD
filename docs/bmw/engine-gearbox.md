# Engine and gearbox

Tags and reference car (B58 engine, 8-speed automatic): [README](README.md). Everything here only **reads**. Never send a write or control service to try something out.

## Control units and routes

| Unit | Address | Route |
|---|---|---|
| Engine (DME) | `0x12` | gateway over the network cable, or the [tunnel over MOST](most-bus.md#diagnostic-tunnel) |
| Gearbox (EGS) | `0x18` | gateway, or the same tunnel: it answered 11 of 11 requests there [verified] |

- Gateway: HSFZ on TCP `6801`, often at `169.254.21.3`. **The reference car has none reachable from the head unit**: no answer to the search on UDP `6811`. So plan for the tunnel. [verified]
- With the ignition on and the engine off, the engine control unit answers with 0 rpm. [verified]
- One request took 260–270 ms through the tunnel in an earlier measurement (revs plus speed about 550 ms), and 67–81 ms to the engine and 50–56 ms to the gearbox in a later one (parked, engine idling, one reader,
  HUD app off). We don't know why they differ, so plan for the slow one. Call data old only after 2 s. [verified]

## What to ask

| Value | Request | Conversion | Tag |
|---|---|---|---|
| Revs | `01 0C` | two bytes ÷ 4 = rpm | [verified] |
| Speed | `01 0D` | one byte = km/h | [verified] |
| Park | `22 DA 2E` to `0x18` | `00 06` = P | [reported: ID6_apps, same car type] |

Boost, air/fuel, ignition, oil and rail pressure, temperatures: candidates with conversions in [SIGNALS.md](../SIGNALS.md). They come from the ID6 apps' source. Check each against an independent gauge first.

**Know the unit before you use its own formula.** `22 F150` returns three bytes that name the engine's or gearbox's software family. The same data number can mean something else on another family, so use a
formula only where it was checked, and the standard `01` values everywhere else. [reported: ID6_apps]

Read once on the reference car, parked, engine idling at about 690 rpm. The requests and replies are [verified]; the conversions gave plausible numbers but were **not** compared with an independent gauge:

| Value | Request | Reply | Reads as |
|---|---|---|---|
| Unit name, engine / gearbox | `22 F150` to `0x12` / `0x18` | `0F 24 28` / `0F 14 B8` | |
| Boost | `22 4205` less the air pressure `22 4201` | `32 28`, `64 40` | 0.00 bar |
| Air/fuel | `22 5889` | `10 09` | 14.7 |
| Intake air, coolant, oil | `01 0F`, `01 05`, `01 5C` | `3F`, `51`, `4A` | 23, 41, 34 °C |
| Gearbox oil | `22 DA12` to `0x18` | `00 45` | 21 °C |

At the same idle `01 0B` gave 95 kPa and `01 33` 100 kPa, so the intake manifold was 0.05 bar below the outside air while `22 4205` showed none: it may be the pressure before the throttle. [inferred]
This car refuses `01 4F` and `01 24` (code `12`), and answers `01 34`. [verified]

Traps in the standard values: `01 0B` (intake pressure) ends at 255 kPa, about 1.5 bar of boost, unless `01 4F` names a larger range; boost is a difference, so read the air pressure (`01 33`) too. [static, SAE J1979]

For a live display use [CDS](car-data.md) for revs and gear. It is faster and puts no load on the engine's network.

## B58 revs, for drawing a rev counter

For the 240 kW B58B30M0 in standard form. We measured none of it at full throttle.

| | rpm | Source |
|---|---|---|
| Greatest torque, 450 Nm | 1,380–5,000 | BMW South Africa data sheet |
| Greatest power | 5,500–6,500 | BMW US press release T0216443EN_US |
| Redline | 7,000 | Wikipedia, BMW B58 |
| Fuel cut | about 7,200 | owners' forum, seen only as a search summary |

A tuned engine has other limits: log them, don't copy them.
