# chusan-billboard

Shows the CHUNITHM (chusan) cabinet **billboard**, the LED panel behind the screen, on a
second monitor. It reads the LED data that [segatools](https://gitea.tendokyu.moe/TeamTofuShop/segatools)
already streams out of the game and draws it as a 10 × 11 LED grid.

- Native Win32 app, a single ~100 KB `billboard.exe`, no runtimes needed
- Fullscreen on the second monitor without ever taking focus from the game
- Low impact: runs below normal priority and only redraws when the LEDs change
- Presets for a cab-like look, plus live tuning

Not affiliated with SEGA. You need your own working chusan setup with segatools.

The code was written with an LLM (Claude).

## Setup

### 1. segatools

The billboard data comes from segatools' **built-in** chuniio. The defaults already work;
check that `segatools.ini` has:

```ini
[led15093]
enable=1              ; emulates the LED boards that drive the billboard

[led]
cabLedOutputPipe=1    ; billboard -> \\.\pipe\chuni_led
```

The pipe only exists with the stock chuniio. If `[chuniio] path=` / `path32=` / `path64=`
(or the `SEGATOOLS_CHUNIIO_PATH*` / `SEGATOOLS_IO_ROOT` environment variables) point to a
custom controller DLL, that DLL replaces it and there is no billboard data.

### 2. Install

Download `billboard.exe` from the [releases](../../releases) and put it in the game's `bin`
folder, next to `launch.bat`.

### 3. Start it with the game

Add two lines to segatools' chusan `launch.bat`:

```bat
@echo off

pushd %~dp0

start "" billboard.exe -preset billboard
start "AM Daemon" /min inject_x64 -d -k chusanhook_x64.dll amdaemon.exe -c config_common.json config_server.json config_client.json config_cvt.json config_sp.json config_hook.json
inject_x86 -d -k chusanhook_x86.dll chusanApp.exe

taskkill /f /im amdaemon.exe > nul 2>&1
taskkill /f /im billboard.exe > nul 2>&1

echo.
echo Game processes have terminated
pause
```

The viewer can start before the game: it shows "waiting for \\.\pipe\chuni_led" and
connects (and reconnects) by itself.

## Usage

```
billboard.exe [options]
```

Started without options (e.g. double-clicked) it shows the help and asks whether to start
with the defaults. `-help` (also `--help`, `-h`, `/?`) only shows the help.

### Where

| Option | |
|---|---|
| *(default)* | fullscreen on the first non-primary monitor (a normal window if there is only one monitor) |
| `-monitor N` | fullscreen on monitor N |
| `-list` | show the monitors and their numbers |
| `-window` | normal resizable window, with live tuning keys |

Fullscreen never takes focus, so it can't knock the game out of fullscreen.
**Close it by double-clicking it** (or Esc when it has focus).

### Look

| Option | |
|---|---|
| `-preset NAME` | `billboard` (default), `square`, `fill`, `billboard-flat`, `square-flat`, `fill-flat` |
| `-gain F` | brightness (default 10, see [brightness](#brightness)) |
| `-aspect W:H` | panel shape, letterboxed: e.g. `9:16`, `5:6`, `1:1`, or `fill` for the whole screen |
| `-glow F` | glow around each LED, 0 = off |
| `-tsize F` | tile size as a fraction of its cell (1 = touching) |
| `-taspect W:H` | tile shape (width:height); `cell` follows the grid cell with even gaps |
| `-round F` | tile corner rounding, 0 = sharp to 1 = fully round |
| `-dots`, `-dot F` | round dots instead of tiles, and their size |
| `-squares` | flat gapless cells (what the `-flat` presets use) |
| `-tiles` | rounded tiles (the default shape) |
| `-raw` | LED bytes straight to the screen: no gain, no sRGB conversion |

Options after `-preset` adjust it further, e.g. `-preset square -gain 8`.

### Presets

| Preset | Key | Look |
|---|---|---|
| `billboard` | `7` | 9:16, tall pills like the real cab (each cab pixel is a vertical stack of 3 LEDs) |
| `square` | `8` | 1:1, square tiles |
| `fill` | `9` | whole screen, tiles stretch with even gaps |
| `…-flat` | `0` toggles | the same panel shape with flat gapless cells |

| | aspect | glow | tsize | taspect | round |
|---|---|---|---|---|---|
| billboard | 9:16 | 0.35 | 0.8 | 0.3 | 1 |
| square | 1:1 | 0.1 | 0.8 | 1 | 0.3 |
| fill | fill | 0.1 | 0.8 | cell | 0.3 |

### Keys

**Preset keys work everywhere, also while the game has focus:** `7` `8` `9` pick
billboard / square / fill, `0` toggles flat (top row or numpad). They are polled with
`GetAsyncKeyState`, the same way segatools reads its own keys, so nothing is intercepted:
the keys still reach the game and every other app. `-nohotkeys` turns this off. If the game
runs as administrator, start the viewer the same way (e.g. both from `launch.bat`).

In `-window` mode the look can also be tuned live; the title bar shows the current settings
as options you can copy into `launch.bat`:

| Key | |
|---|---|
| `a` | panel aspect: 5:6, 5:7, 4:6, 9:16, 1:1, fill |
| `+` `-` | gain |
| `g` | glow: 0.2, 0.1, 0.35, off |
| `s` | shape: tiles, dots, flat |
| `[` `]` | tile size |
| `,` `.` | tile narrower / wider |
| `\` | tile shape back to "follow the cell" |
| `o` | corner rounding |
| `d` | dot size |
| `r` | raw on / off |

### Grid and wiring

The defaults match the cab and normally don't need changing.

| Option | |
|---|---|
| `-rows N` | LEDs per column (default 10) |
| `-lcols N` / `-rcols N` | columns on board 0 (left) / board 1 (right) (default 5 / 6) |
| `-lstart top\|bottom` / `-rstart top\|bottom` | where each board's first column starts (default top / bottom) |
| `-lmirror` / `-rmirror` | the board's first column is its rightmost |

### Other

| Option | |
|---|---|
| `-test` | no game needed: one LED walks through the LED order (checks the mapping) |
| `-udp HOST:PORT` | also send every frame as a UDP datagram, e.g. to the macOS preview |
| `-nohotkeys` | don't react to 7 8 9 0 outside the window |

## How it works

segatools emulates the cab's 15093-06 LED boards and, with `cabLedOutputPipe=1`, writes their
data to `\\.\pipe\chuni_led`:

- Each packet is `0xE0`, a board number, then RGB bytes. Data bytes `0xE0` / `0xD0` are sent
  as `0xD0` followed by the byte minus 1.
- Board 0 has 53 LEDs: `[0..49]` snake through the left half of the billboard (5 columns of
  10, the first starting at the top), `[50..52]` are the air tower LEDs.
- Board 1 has 63 LEDs: `[0..59]` are the right half (6 columns, the first starting at the
  bottom), `[60..62]` the air tower LEDs.
- Board 2 is the slider; the viewer ignores it.

### Brightness

The game drives the real LEDs dim: white is only about 23/255 per channel and colours peak
around 60-77. LEDs look bright at those levels, a monitor doesn't. The viewer treats the
values as linear light, multiplies them by `-gain` (default 10, so the game's white becomes
full white), blends dots and glow in linear light and converts to sRGB at the end. An LED that
would overflow is scaled down as a whole, so bright colours keep their hue.

### Performance

The game must never lose a frame, so:

- the whole process runs at **below-normal priority**;
- only the pipe reader thread is time-critical: it just drains and decodes, so segatools'
  pipe writer never waits on the viewer;
- frames are rendered only when the LEDs change (about 17 updates/s at most), and only the
  panel area is redrawn.

At 1080p rendering takes about 0.7 ms (billboard) to 2 ms (fill) per update on an Apple M-series
CPU, i.e. a few percent of one core; expect a few times that on older PCs.

Note: as long as a reader is connected, segatools' own pipe thread busy-loops on its LED mutex
(`games/chuniio/pipeimpl.c`). That's in segatools, not in this viewer.

### Limitations

- segatools only forwards the LED boards' "set immediately" command. Fades and buffered
  updates are not passed on, so effects that use them won't show.
- With a real slider (`[slider] enable=0`) the game talks to it directly and segatools never
  sees the slider LEDs. The viewer only shows the billboard anyway.

## Building

Everything is plain C (plus a small Objective-C preview for macOS). The Windows exes are
cross-compiled with [zig](https://ziglang.org/) `cc`, 0.13 or newer:

```sh
./build.sh                     # zig on PATH
ZIG=/path/to/zig ./build.sh    # or point at it
```

This builds into `out/`:

| | |
|---|---|
| `billboard.exe` | the viewer |
| `fakepipe.exe` | stands in for segatools' pipe (test pattern), to try the viewer without the game |
| `test_decode` | decoder test, run by the build |
| `render_rec` | renders frames from a recording into a PNG |
| `bench` | renderer benchmark on a recording |
| `macview` | macOS preview (macOS only) |

Building on Windows works with the same zig commands:

```bat
zig cc -target x86_64-windows-gnu -O2 -s -Wl,--subsystem,windows -o billboard.exe src\billboard.c -luser32 -lgdi32 -lshell32 -lws2_32
```

### Source

| File | |
|---|---|
| `src/billboard.c` | the Windows viewer (pipe reader, window, keys) |
| `src/decode.h` | packet decoder / encoder |
| `src/render.h` | the renderer, options, presets and keys, shared by every frontend |
| `src/fakepipe.c` | fake segatools pipe |
| `src/test_decode.c` | decoder fuzz test |
| `tools/` | macOS preview, recorder, PNG renderer, benchmark |

## Developing without the cab

`billboard.exe -udp HOST:PORT` mirrors the frames over UDP, so the look can be worked on
from another machine:

```sh
out/macview                           # live preview on udp/47620 (same renderer as the exe)
tools/udprec.py rec/session.bin       # record frames to a file
out/macview -replay rec/session.bin   # replay a recording, looping
tools/udpview.py                      # terminal preview, no build needed
out/render_rec rec/session.bin out.png 300 420 -preset fill 484 694   # PNG of chosen moments
```

macview takes the same look options and keys as the exe, plus `-from S` / `-to S` (replay
range), space (pause), left / right (seek 10 s, shift: 60 s) and `-snap FILE.png` (saves the
rendered frame about once a second).

A recording is a series of packets: float64 little-endian Unix time, uint16 little-endian
length, then the packet (`board`, RGB bytes).

## License

[Unlicense](LICENSE): public domain, do whatever you like with it.
