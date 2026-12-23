# Live car data: CDS

iDrive has a data service, CDS, that apps can subscribe to. It costs no diagnostic traffic and is faster than asking the engine. Tags and reference car: [README](README.md).

## Subscribing

From a plugin, through `PluginApp` in `libAppFramework`: `cdsAddPropertyChangedEventHandler(name, interval, handler)`, `cdsGetPropertyAsync`, `cdsIsPropertyAvailable`,
`cdsRemovePropertyChangedEventHandler`. [verified] for the first

- Values arrive as JSON text in UTF-16.
- **Only changes are sent.** Nothing for minutes is normal: gear was silent for 108 s, revs for 32 s at steady idle. Repeat the last value yourself, and don't take silence for a fault. [verified]
- The same when reading a log: the current gear may be thousands of lines back.
- Updates come at about **twice** the interval you ask for: 50 gives about 100 ms, 500 about 1 s. Shorter intervals are untested. [inferred from two cases]
- The names match BMW's Connected Apps. A good list is in [BimmerGestalt/AAIdrive](https://github.com/BimmerGestalt/AAIdrive) (`CDSMetrics.kt`).

## Values

| Name | Example | Meaning | Rate | Tag |
|---|---|---|---|---|
| `engine.RPMSpeed` | `{"RPMSpeed":660}` | revs, whole numbers | about 10 a second | [verified] |
| `driving.gear` | `{"gear":5}` | `1` N, `2` R, `3` P, **`5`–`12` = 1st–8th**; the same in D and S | on change | [verified] |
| `driving.mode` | `{"mode":3}` | `3` Comfort, `4` Sport, `5` Sport+, `7` Eco Pro | on change | [verified] |
| `driving.speedActual`, `driving.speedDisplayed` | | km/h, true and as displayed | on change | [verified] |
| `navigation.GPSPosition` | `{"GPSPosition":{"latitude":…,"longitude":…}}` | degrees | 1 a second | [verified] |
| `navigation.GPSExtendedInfo` | `{"GPSExtendedInfo":{"altitude":…,"heading":…,"quality":…,"speed":…}}` | see below | 1 a second | [verified] |
| `driving.gearboxType` | `{"error":400}` | not available on this car | – | [verified] |

A change of driving mode passes through the ones between: Sport+ to Eco Pro reports `4`, `3`, then `7`. [verified]

## GPS

- **`heading` counts counter-clockwise from north** (90 = west), 0–360, in steps of 1.40625°. Compass direction = `(360 − heading) mod 360`. Checked over 560 pairs of positions on a drive: median error 0.2°. [verified]
- `speed` is roughly cm/s. `altitude` `32767` means unknown. `quality` was 34 after a cold start and 418–511 with a good fix. [verified]
- **The position jumps.** In 22 of 628 seconds it was more than 10–15 m off, at worst 48–77 m sideways, with `quality` still high. [verified]
- Take the direction from `heading`, not from two positions. When parked or creeping, positions give no direction.
- **It can be completely wrong.** Once the car reported a place on another continent and jumped 12 km in 10 s, probably through jamming. Don't use it to decide whether the car moves; use speed and gear. [verified] / cause [inferred]
- If you repeat values for freshness, stop when the source goes quiet (we use 2.5 s), or a tunnel freezes the last place.

## Which source for what

| Need | Use | Why |
|---|---|---|
| revs for a display | CDS | 0.1 s, against 0.26 s for one request through the diagnostic tunnel |
| gear | CDS | never calculate it from revs and speed |
| oil, boost, temperatures | [diagnostics](engine-gearbox.md) | we have not looked for them in CDS |
