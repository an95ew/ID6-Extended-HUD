# Engine and gearbox

Tags and reference car (B58 engine, 8-speed automatic): [README](README.md). Everything here only **reads**. Never send a write or control service to try something out.

## Control units and routes

| Unit | Address | Route |
|---|---|---|
| Engine (DME) | `0x12` | gateway over the network cable, or the [tunnel over MOST](most-bus.md#diagnostic-tunnel) |
| Gearbox (EGS) | `0x18` | gateway; through the tunnel our request gave no value |

- Gateway: HSFZ on TCP `6801`, often at `169.254.21.3`. **The reference car has none reachable from the head unit**: no answer to the search on UDP `6811`. So plan for the tunnel. [verified]
- With the ignition on and the engine off, the engine control unit answers with 0 rpm. [verified]
- One request takes 260–270 ms through the tunnel, revs plus speed about 550 ms. Call data old only after 2 s. [verified]

## What to ask

| Value | Request | Conversion | Tag |
|---|---|---|---|
| Revs | `01 0C` | two bytes ÷ 4 = rpm | [verified] |
| Speed | `01 0D` | one byte = km/h | [verified] |
| Park | `22 DA 2E` to `0x18` | `00 06` = P | [reported: ID6_apps, same car type] |

Boost, air/fuel, ignition, oil and rail pressure, temperatures: candidates with conversions in [SIGNALS.md](../SIGNALS.md). They come from the ID6 apps' source. Check each against an independent gauge first.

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
