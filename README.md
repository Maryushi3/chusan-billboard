# chusan-billboard

Shows the CHUNITHM (chusan) cabinet **billboard**, the LED panel behind the screen, on a
second monitor. It reads the LED data that [segatools](https://gitea.tendokyu.moe/TeamTofuShop/segatools)
already streams out of the game and draws it as a 10 × 11 LED grid.

- Native Win32 app, a single ~100 KB `billboard.exe`, no runtimes needed
- Fullscreen on the second monitor without ever taking focus from the game
- Low impact: runs below normal priority and only redraws when the LEDs change
- Presets for a cab-like look, plus live tuning

There's also **`towers.exe`**, a second viewer that shows the same LEDs as a field of
glowing towers in a dark blue void, inspired by the PS2 boot screen, with a CRT and
composite-video look. See [towers.exe](#towersexe).

And **`sgb.exe`** shows them as if a Super Game Boy were running the billboard: the LEDs on
the Game Boy screen inside the SGB border, through the same CRT. See [sgb.exe](#sgbexe).

Not affiliated with SEGA, Sony or Nintendo. You need your own working chusan setup with segatools.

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

## towers.exe

The same billboard LEDs as a field of square towers seen from above, in a dark blue haze
with floating lights, inspired by the PS2 boot screen. Each LED is a 2 × 2 patch of towers
in the middle of the field; lit towers glow in their LED's colour and rise, and the picture
radiates out over the towers around it. The camera drifts slowly (or stays still, for
readability). It's drawn through a composite-video and CRT simulation: colour bleed,
ringing, dot crawl, noise, phosphor persistence, halation, convergence error, interlace,
scanlines and an aperture grille.

It uses the same segatools setup as `billboard.exe` (run one or the other). Put
`towers.exe` in the game's `bin` folder and start it from `launch.bat` the same way:

```bat
start "" towers.exe
...
taskkill /f /im towers.exe > nul 2>&1
```

The screen stays black while the game loads. With the first LEDs that aren't all dark the
boot animation plays (towers rising out of the haze) and blends into the live picture;
when the game closes it fades back to black.

It needs a GPU with OpenGL 2.1 (any from the last ~15 years). Drawing is on the GPU and the
CPU only builds the scene, so it can run at 60 fps next to the game. Like `billboard.exe`
it runs below normal priority and never takes focus. Close it by double-clicking it.

### Menu and keys

These work everywhere, also while the game has focus. They're polled with
`GetAsyncKeyState`, so they still reach the game and every other app. `-nohotkeys` turns
them off (in `-window` mode the menu keys then work while the window has focus).

| Key | |
|---|---|
| `Enter` | open the menu / accept |
| arrows | up / down: move, left / right: change the value |
| `Right Shift` | back (closes the menu at the top) |
| `0` | drift / static camera |
| `9` | low-res / native resolution |
| `8` | the whole CRT and composite look on / off |

The menu has the camera, resolution and upscaling, every CRT and composite effect
(off / low / medium / high), and the look of the towers and lights. Changes are saved to
`towers.ini` next to `towers.exe` when the menu closes (and on the `0` `9` `8` keys) and
loaded at the next start. Options on the command line override them.

### Options

`towers.exe -help` lists them. Started without options from Explorer it shows the help
first; from `launch.bat` it starts right away.

| Option | Default | |
|---|---|---|
| `-monitor N`, `-list`, `-window` | | where, as for `billboard.exe` |
| `-static` / `-drift` | drift | straight-down camera / slow sway |
| `-native` / `-lowres` | lowres | screen resolution / PS2-like `-lines N` rows (448) scaled up |
| `-blocky` | smooth | low-res: sharp pixels instead of smooth scaling |
| `-fps N` | 60 | frame rate (vsynced) |
| `-nocrt` / `-crt` | on | the CRT and composite look |
| `-scan N` `-bleed N` `-ring N` `-crawl N` `-noise N` `-persist N` `-halo N` `-conv N` | 2 2 2 1 1 1 2 1 | scanlines, colour bleed, ringing, dot crawl, noise, persistence, halation, convergence: 0 = off .. 3 = high |
| `-interlace N` | 1 | interlaced scanlines |
| `-lsize N` | 1 | scanline size: 0 = fine (~360 lines at any height), 1 = TV (~270) |
| `-rowmatch N` | 0 | low-res: 1 = one picture row per scanline |
| `-patch N` | 2 | towers per LED (N × N) |
| `-jitter F` | 3 | tower height variation |
| `-gain F` | 10 | brightness, as for `billboard.exe` |
| `-bloom F`, `-orbs N` | 0.6, 7 | bloom strength, number of floating lights |
| `-reach F`, `-delay F` | 7, 0.03 | how far (towers) and how fast (s per tower) the picture radiates |
| `-dsize F`, `-zoom F` | 0.72, 1 | display size (static camera), drift camera distance |
| `-boot S` | 4 | seconds of boot animation before the LEDs take over |
| `-nofiller` | | only the display, no towers around it |
| `-test` | | no game: 3 s black, then one LED walks the LED order |
| `-nohotkeys` | | no global keys |

The grid and wiring options (`-rows`, `-lcols`, ...) are the same as `billboard.exe`'s.

## sgb.exe

The billboard LEDs on a Game Boy screen inside a Super Game Boy border, as if the cab's
billboard were a Game Boy game running on a SNES. The 11 × 10 LEDs are 12 × 12 tiles on the
Game Boy's real 160 × 144 pixel grid, in the 256 × 224 SNES picture, scaled up by a whole
number and drawn through the same composite and CRT look as `towers.exe`.

Colours (switchable): **GREEN** (four shades of green with ordered dithering, by how light
each LED looks), **GBC** (15-bit Game Boy Color) and **GBC LCD** (the same through the
washed-out colours of the GBC screen). Auto exposure lifts dim scenes (up to 4×).

### The border and the boot animation

`sgb.exe` has our own parody border built in: the Super Game Boy border reading
**"SEGA CHUNITHM X-Verse-X"** (`sgb/border_chuni.png`). With just `sgb.exe` that's what you
get, without a boot animation.

The original border and the boot animation are Nintendo's, so they're not in this repo or
the exe: you supply them. Look for the sprite sheet **"Border #02 & #03, and Intro (NTSC)"**
of the Super Game Boy (830 × 2328 pixels), then cut the files out of it:

```sh
python3 sgb/make_assets.py "SHEET.png" out/             # the original border and boot
python3 sgb/make_assets.py "SHEET.png" out/ --parody    # the boot for the built-in border
```

(needs Pillow, and numpy for `--parody`) and put them next to `sgb.exe`:

- `border.png` is used instead of the built-in border if it's there (unless the menu's
  BORDER is set to BUILT-IN, or `-builtin`). Any border works if it's 256 pixels wide (or
  512, 768, ...): the screen hole is found by itself.
- `intro.png` is the boot animation. It plays only if its last picture is the border in
  use, so the original boot goes with the original border and the `--parody` one with the
  built-in border (`--parody` also writes the built-in border as `border.png`, which you can
  leave out).

### Setup

The same segatools setup as `billboard.exe` (run one viewer at a time). Put `sgb.exe` (and
`border.png` / `intro.png` if you made them) in the game's `bin` folder and start it from
`launch.bat`:

```bat
start "" sgb.exe
...
taskkill /f /im sgb.exe > nul 2>&1
```

The screen stays off while the game loads. With the first LEDs that aren't all dark the CRT
turns on (a line opening up to the full picture) and the boot animation, if there is one,
plays with the real Super Game Boy's timing (7.4 s), then the billboard takes over. When the game closes it
fades to black and is off again, so the next start boots again.

It needs OpenGL 2.1, runs below normal priority, never takes focus and closes with a
double-click, like `towers.exe`.

### Menu and keys

`Enter` opens the menu / accepts, arrows move (up / down) and change the value (left /
right), `Right Shift` goes back (and closes it at the top). They work also while the game
has focus (`-nohotkeys` turns that off). The menu has the colours, auto exposure,
brightness, pixel aspect, background, the CRT look and its resolution, every CRT and
composite effect and the boot animation. Changes are saved to `sgb.ini` next to `sgb.exe`
when the menu closes; options on the command line override them.

### Options

`sgb.exe -help` lists them.

| Option | Default | |
|---|---|---|
| `-monitor N`, `-list`, `-window` | | where, as for `billboard.exe` |
| `-color X` | gbc | `green`, `gbc` or `lcd` |
| `-noauto` / `-auto` | on | auto exposure |
| `-gain F` | 10 | brightness, as for `billboard.exe` |
| `-par` / `-square` | square | 8:7 SNES pixel aspect |
| `-extend` / `-letterbox` | extend | fill the screen around the picture with the border's outer colour, or black |
| `-nocrt` / `-crt` | on | the CRT and composite look (off: sharp pixels) |
| `-res X` | lines | where the CRT runs: `native`, `quarter` (half width and height) or `lines` (the SNES's 224 lines, one scanline each, 240p) |
| `-scan N` `-bleed N` `-ring N` `-crawl N` `-noise N` `-persist N` `-halo N` `-conv N` | 2 2 2 1 1 1 2 1 | as for `towers.exe` |
| `-interlace N`, `-lsize N`, `-bloom F` | 1, 1, 0.4 | as for `towers.exe` (no interlace in `lines`) |
| `-noboot` / `-boot` | on | the boot animation |
| `-builtin` / `-fileborder` | file | the built-in border even if there's a `border.png` |
| `-border FILE`, `-intro FILE` | next to the exe | other pictures |
| `-fps N` | 60 | frame rate (vsynced) |
| `-test` | | no game: one LED walks the LED order |
| `-nohotkeys` | | no global keys |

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

`towers/build.sh` builds the towers viewer the same way (same `ZIG=` variable) into `out/`:

| | |
|---|---|
| `towers.exe` | the towers viewer |
| `tw_rec` | renders a recording through the same OpenGL renderer to PNGs or raw video (macOS only) |

`sgb/build.sh` builds the Super Game Boy viewer the same way into `out/`:

| | |
|---|---|
| `sgb.exe` | the Super Game Boy viewer |
| `sgb_rec` | renders a recording through the same OpenGL renderer to PNGs or raw video (macOS only); `-border`, `-intro FILE START` and `-poweron T` for the pictures, boot and CRT power-on |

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
| `towers/towers.c` | the towers viewer (pipe reader, window, OpenGL context, keys) |
| `towers/towers.h` | the towers scene: field, radiating, camera, boot sequence, options |
| `towers/tw_gl.h` | its OpenGL renderer, composite and CRT passes, menu drawing |
| `towers/tw_menu.h` | the settings menu and `towers.ini` |
| `towers/tw_rec.c` | recording renderer for macOS |
| `sgb/sgb.c` | the Super Game Boy viewer (pipe reader, window, OpenGL context, keys, picture loading) |
| `sgb/sgb.h` | the SNES picture: tiles, colours, auto exposure, border, boot timing, power on / off |
| `sgb/sgb_gl.h` | its OpenGL renderer, composite and CRT passes, CRT power-on, menu drawing |
| `sgb/sgb_menu.h` | the settings menu and `sgb.ini` |
| `sgb/sgb_rec.c` | recording renderer for macOS |
| `sgb/make_assets.py` | cuts `border.png` and `intro.png` out of the sprite sheet |
| `sgb/border_chuni.png` | the SEGA CHUNITHM X-Verse-X parody border, built into `sgb.exe` |
| `sgb/border_chuni.h` | the same, as data for the exe (made by `sgb/embed_border.py`) |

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

For the towers viewer, `tw_rec` renders the same recordings with the same OpenGL code:

```sh
out/tw_rec rec/session.bin out.png 1920 1080 480 540     # PNG contact sheet of moments
out/tw_rec rec/session.bin - 1920 1080 -video 440 470 30 | \
    ffmpeg -f rawvideo -pix_fmt bgr0 -s 1920x1080 -r 30 -i - out.mp4
out/tw_rec rec/session.bin - 1920 1080 -connect 3 -video 0 15 30 | ...   # black, boot, live
out/tw_rec rec/session.bin out.png 1920 1080 -keys enter,down,enter 480    # with the menu open
out/tw_rec rec/session.bin - 1920 1080 -bench 450 300    # frame time
```

It takes the same options as `towers.exe`.

A recording is a series of packets: float64 little-endian Unix time, uint16 little-endian
length, then the packet (`board`, RGB bytes).

## License

[Unlicense](LICENSE): public domain, do whatever you like with it.
