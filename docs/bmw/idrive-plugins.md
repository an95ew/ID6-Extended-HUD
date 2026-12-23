# iDrive menu and plugins (NBT Evo, iDrive 6)

How your own app gets into the iDrive menu. Tags and reference car: [README](README.md). A complete example with source: ExtendedHUD in this repository.

## How it is loaded

- `HmiMain3D` reads every `*.manifest` below `/var/opt/hmi/data/ID5/Plugins/` when it starts. The folder may not exist on a factory car. [verified]
- A plugin is a folder with a manifest, a menu description (XML) and a library. In the manifest, `{pluginDir}` stands for its own folder. [verified]
- Each plugin needs its **own connector number**. Known ones in use by hobby apps: `100`, `102`–`104`, `107`, `111`, `112`, `120`, `121`. [static]
- Changes to manifest, XML or library need an iDrive restart. [verified]
- No coding was needed on the reference car. [verified] Other cars may need apps coding (`A4A`, remote apps). [reported]

## Library compatibility

- The plugin library links to BMW's `libAppFramework.A.so` and `libCoreFramework.A.so`. **These differ between firmware versions.** Copy the pair from your own car, build against it, and check that every
  `bmw::` symbol resolves *before* you install. Don't publish the files. [verified]
- Compiler: GCC 4.4.2 for ARM from QNX SDP 6.5 ([BUILD.md](../BUILD.md)). [verified]
- To recognise the pair of `NBTevo_X20511I`:

| File | Bytes | SHA-256 |
|---|---|---|
| `libAppFramework.A.so` | 51,612 | `86afbba9f4b91b6b20c0765bcef1d4f1798ee8cf6bcff7f6765d8fa9e9d6ea2f` |
| `libCoreFramework.A.so` | 95,456 | `3130e897b9809347783f107010c85eb66a8cb348b33d6525fc11a482932b2f32` |

## Menu rules

- Actions, models, pages, controls and the entry button share **one number space**. Never reuse or renumber: the menu keeps a cache (`RHMI-Cache`). [static]
- Every `raAction` needs a handler with the same number in your code. If it is missing, the row does nothing and nothing is logged.
- Radio buttons don't switch each other off; your code does. [static]
- **A page with fixed positions does not scroll.** With rows 58 px high from y 125, the seventh is off the screen. Keep to six and use sub-pages. [verified]
- Long labels are cut: about 30 characters without a width, about 40 at 900 px. [verified]
- Properties: `1` enabled (grey when off), `2` selectable, `3` visible, `20`/`21` position. `1` and `2` are [verified], `3` is [static].
- Plain ASCII labels are the safest across languages.

## Don't block the menu

Handlers run on the thread that draws iDrive. Do no network, bus or long file work there.

- Put the work in a separate program and start it with `posix_spawn()`. `fork()` is refused once a process has threads. [verified]
- Save settings by writing a temporary file and renaming it.
- If a new call could crash the menu at start, write a guard file before it and delete it some seconds later. If the file is still there at the next start, skip the call. That prevents an endless restart.
- UDP ports are shared by all plugins on the machine. In use by known apps: `42860`, `42863`, `42873`. [verified]

## Install, update, remove

1. List the folder before you change anything, and copy what is there.
2. Upload as `.new`, read back, compare SHA-256, then `mv`. Running programs and loaded libraries keep the old file until they restart.
3. A changed library or menu needs an iDrive restart; a changed worker program only its own restart.
4. Remove: delete your folder, restart iDrive.

One published display app was withdrawn after some head units ended up in a restart loop. [reported: iDriveDeck 0.8.0] Have the way back ready before you install.
