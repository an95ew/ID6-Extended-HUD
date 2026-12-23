# Head unit: NBT Evo (iDrive 6)

Tags and reference car: [README](README.md).

## Two computers

| | `hu-jacinto` | `hu-omap` |
|---|---|---|
| Job | MOST server, radio side; SSH lands here | the iDrive screen (`HmiMain3D`), plugins |
| Address on the network cable | `169.254.199.99` | `169.254.199.119` |
| CPU | one core, 600 MHz Cortex-A8 | two cores |
| `/tmp` (memory, lost on sleep) | `/dev/shmem` | `/fs/ram5` |

[verified] QNX 6.5.0, 32-bit ARM little-endian (`armle`), screen 1440×540. Some units have only one computer. [static]

- Run a command on the other one: `on -f hu-omap <command>`. Its files appear under `/net/hu-omap/…`. Not every path does: use `on -f hu-omap cat <file>` if one seems empty. [verified]
- **Floating-point drawing on `hu-jacinto` was about 180 times slower than on a current laptop.** Precalculate, use integers, or run on `hu-omap`. [verified]

## Access

- SSH is closed until it is unlocked over the network (ENET) cable; see [INSTALL.md](../../INSTALL.md). Keep the password out of files, logs and chats.
- Only old algorithms are offered: host key `ssh-rsa`, `diffie-hellman-group14-sha1`, `aes128-cbc`, `hmac-sha1`. Newer SSH clients need them switched on for this host. [verified]
- "Host is down" just after plugging in usually means an empty address table, not a locked unit: `ping -b en<N> 169.254.255.255` first (macOS). [verified]
- An iDrive restart cuts the connection; a laptop going to sleep can drop the adapter. [verified]

## Tools that are missing

`chmod` (only on `hu-jacinto`), `cksum`, `df`, `wc`, `head`, `tail`, `printf`, `date`, `scp`, `sftp`, and `libstdc++.so.6`. [verified]

| You want | Do |
|---|---|
| copy a file there | `ssh … 'cat > file.new' < file` |
| check it | read it back with `cat`, compare SHA-256 on the laptop |
| make it executable | `on -f hu-omap chmod 755 …`; on `hu-jacinto`: `cp /bin/cat X`, then `cat > X` (keeps the mode) |
| replace a file in use | write `X.new`, check it, then `mv X.new X`; never overwrite in place |
| process CPU time | `pidin times`, twice, some seconds apart |
| time since start | `pidin times`; `BootTime` in `pidin info` is wrong (no clock) |
| open ports | `on -f hu-omap sockstat` |

Plain C programs that need only `libc`, `libm`, `libsocket` run. A program linked to `libstdc++.so.6` doesn't load. [verified]

## Storage

| Path on `hu-omap` | What | Tag |
|---|---|---|
| `/var` → `/fs/sda1` | writable and permanent; plugins live here | [verified] |
| `/fs/sda0` | system, mounted read-only | [verified] |
| `/fs/sda0/repository/istep/opt/hmi/ID5/lib` | `libAppFramework.A.so`, `libCoreFramework.A.so`; on units with one computer `/opt/hmi/ID5/lib` | [verified] / [static] |

From `hu-jacinto` the plugin folder is `/net/hu-omap/fs/sda1/opt/hmi/data/ID5/Plugins`.

## Sleep and restart

- After locking, the head unit sleeps after a while and starts fresh. `/tmp` on both computers is then empty. SSH stayed unlocked over one such sleep. [verified]
- Restarting iDrive: hold the volume knob for about 30 s. Programs and menus start again. **The cluster doesn't restart**, so what a test left visible there stays. [verified]
- A plugin's background program runs from start until sleep, with the ignition off too. Poll nothing you don't need. Whether steady polling keeps a locked car awake is open. [static]
- Never lock the car with the laptop on the cable: it is expected to keep the car awake. [inferred]
- Ignition on with the engine off for about 20 minutes gave no battery warning. [verified] Keep an eye on it anyway.

## Pictures in the menu

The car picture in My Vehicle on an F34 is `/fs/sda0/opt/hmi/ID5/data/ro/bmw/id6l/assetDB/Domains/Main/Heroes/hero_myvehicle_F34/id6hero_f34.png`, 378×243, RGBA. [verified]

- **The menu expects premultiplied alpha**: colour values no larger than alpha, or edges glow white. [verified]
- The file shares its data (hard link) with a factory copy under `/fs/sda0/repository/istep/opt/…`. Writing in place would destroy both: write a new file and `mv` it. The copy is the way back. [verified]
- This is the system partition. It must be mounted writable for a moment (`mount -uw`, then `mount -ur`). A mistake here can cost you the head unit: back up first.
