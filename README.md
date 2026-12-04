# chusan-billboard

Shows the CHUNITHM (chusan) cabinet **billboard**, the LED panel behind the screen, on a
second monitor. It reads the LED data that [segatools](https://gitea.tendokyu.moe/TeamTofuShop/segatools)
already streams out of the game and draws it as a 10 × 11 LED grid.

- Native Win32 app, a single ~200 KB `billboard.exe`, no runtimes needed (OpenGL 2.1)
- Fullscreen on the second monitor without ever taking focus from the game
- Low impact: runs below normal priority, chusan always wins
- Several viewers, switched live from the menu:
  - **billboard**: the LEDs as glowing tiles, like the cab's own billboard, with presets
    and live tuning
  - **towers**: a field of glowing towers in a dark blue void, inspired by the PS2 boot
    screen, with a CRT and composite-video look. See [the towers viewer](#the-towers-viewer).
  - **sgb**: as if a Super Game Boy were running the billboard: the LEDs on the Game Boy
    screen inside the SGB border, through the same CRT. See
    [the Super Game Boy viewer](#the-super-game-boy-viewer).
  - **xp**: a Windows XP desktop on Bliss with the LEDs in Notepad (as text art) or in
    Paint (drawn on the canvas). See [the Windows XP viewer](#the-windows-xp-viewer).

Not affiliated with SEGA, Sony, Nintendo or Microsoft. You need your own working chusan setup with segatools.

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
folder, next to `launch.bat`. That's all the billboard and towers viewers need.

The sgb viewer's original border and boot animation and the xp viewer's pictures are
Nintendo's and Microsoft's, so they're not included: you make them once yourself, from your
own copies, with the scripts in this repo (clone it or take a release's source zip). They
need Python 3 with Pillow and numpy (`pip install pillow numpy`):

```sh
python3 sgb/make_assets.py "SHEET.png" out/          # sgb: border.png, intro.png
python3 xp/make_assets.py "WINXP.iso" out/ --bliss   # xp: xp.png, bliss.jpg
```

Then copy those files from `out/` next to `billboard.exe`. Where to find the sprite sheet
and the XP CD (and a bigger Bliss): [the border and the boot
animation](#the-border-and-the-boot-animation) and [the Windows XP viewer's
setup](#setup-2). Without them, sgb shows its built-in parody border without a boot animation, and xp just
Paint's canvas on the wallpaper (or XP's plain blue).

### 3. Start it with the game

Add two lines to segatools' chusan `launch.bat`:

```bat
@echo off

pushd %~dp0

start "" billboard.exe
start "AM Daemon" /min inject_x64 -d -k chusanhook_x64.dll amdaemon.exe -c config_common.json config_server.json config_client.json config_cvt.json config_sp.json config_hook.json
inject_x86 -d -k chusanhook_x86.dll chusanApp.exe

taskkill /f /im amdaemon.exe > nul 2>&1
taskkill /f /im billboard.exe > nul 2>&1

echo.
echo Game processes have terminated
pause
```

The viewer can start before the game: the screen stays black until the game sends its first
LEDs that aren't all dark, then the viewer powers on (with its boot animation, if it has
one). When the game closes it fades back to black. It connects (and reconnects) by itself.

## Usage

```
billboard.exe [options]
```

Started without options from Explorer (double-clicked) it shows the help and asks whether to
start with the defaults; from `launch.bat` it starts right away. `-help` (also `--help`,
`-h`, `/?`) only shows the help; `-help towers` (or `sgb`, `xp`, `billboard`) shows that viewer's
options.

### Viewer and menu

| Option | |
|---|---|
| `-viewer NAME` | `billboard` (default), `towers`, `sgb` or `xp` |

**The menu**: `Enter` opens it / accepts, arrows move (up / down) and change the value
(left / right), `Right Shift` goes back (and closes it at the top). Its first row, VIEWER,
switches viewers live: the one on screen fades out, then the new one powers on. The rest of
the menu is the shown viewer's own settings.

The menu keys and the viewers' number keys work everywhere, also while the game has focus.
They are polled with `GetAsyncKeyState`, the same way segatools reads its own keys, so
nothing is intercepted: the keys still reach the game and every other app. `-nohotkeys`
turns this off (then they work only while the window has focus). If the game runs as
administrator, start the viewer the same way (e.g. both from `launch.bat`).

Settings are saved to `billboard.ini` next to the exe when the menu closes (and on the
number keys): the viewer in use and a section per viewer. Options on the command line
override them. A `towers.ini` or `sgb.ini` from the old separate exes is read once, for a
viewer that has no section yet.

### Where

| Option | |
|---|---|
| *(default)* | fullscreen on the first non-primary monitor (a normal window if there is only one monitor) |
| `-monitor N` | fullscreen on monitor N |
| `-list` | show the monitors and their numbers |
| `-window` | normal resizable window, with live tuning keys |

Fullscreen never takes focus, so it can't knock the game out of fullscreen.
**Close it by double-clicking it** (or Esc when it has focus).

### Look (billboard viewer)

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

Options after `-preset` adjust it further, e.g. `-preset square -gain 8`. The menu has
PRESET and FLAT.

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

`7` `8` `9` pick billboard / square / fill, `0` toggles flat (top row or numpad); these
work everywhere and are saved.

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
| `-fps N` | frame rate (default 60, vsynced) |
| `-nohotkeys` | keys only while the window has focus |

## The towers viewer

The same billboard LEDs as a field of square towers seen from above, in a dark blue haze
with floating lights, inspired by the PS2 boot screen. Each LED is a 2 × 2 patch of towers
in the middle of the field; lit towers glow in their LED's colour and rise, and the picture
radiates out over the towers around it. The camera drifts slowly (or stays still, for
readability). It's drawn through a composite-video and CRT simulation: colour bleed,
ringing, dot crawl, noise, phosphor persistence, halation, convergence error, interlace,
scanlines and an aperture grille.

Pick it with VIEWER in the menu, or `-viewer towers` (e.g. `start "" billboard.exe -viewer
towers` in `launch.bat`).

The screen stays black while the game loads. With the first LEDs that aren't all dark the
CRT turns on (a line opening up to the full picture, then the tube warming up, 2 s; a fade
in with the CRT look off), then the boot animation plays (towers rising out of the haze)
and blends into the live picture; when the game closes it fades back to black.

Drawing is on the GPU and the CPU only builds the scene, so it can run at 60 fps next to
the game.

### Keys

| Key | |
|---|---|
| `0` | drift / static camera |
| `9` | low-res / native resolution |
| `8` | the whole CRT and composite look on / off |

The menu has the camera, resolution and upscaling, every CRT and composite effect
(off / low / medium / high), and the look of the towers and lights.

### Options

`billboard.exe -help towers` lists them.

| Option | Default | |
|---|---|---|
| `-static` / `-drift` | drift | straight-down camera / slow sway |
| `-native` / `-lowres` | lowres | screen resolution / PS2-like `-lines N` rows (448) scaled up |
| `-blocky` | smooth | low-res: sharp pixels instead of smooth scaling |
| `-nocrt` / `-crt` | on | the CRT and composite look |
| `-scan N` `-bleed N` `-ring N` `-crawl N` `-noise N` `-persist N` `-halo N` `-conv N` | 2 2 2 1 1 1 2 1 | scanlines, colour bleed, ringing, dot crawl, noise, persistence, halation, convergence: 0 = off .. 3 = high |
| `-interlace N` | 1 | interlaced scanlines |
| `-lsize N` | 1 | scanline size: 0 = fine (~360 lines at any height), 1 = TV (~270) |
| `-rowmatch N` | 0 | low-res: 1 = one picture row per scanline |
| `-patch N` | 2 | towers per LED (N × N) |
| `-jitter F` | 3 | tower height variation |
| `-gain F` | 10 | brightness, as for the billboard viewer |
| `-bloom F`, `-orbs N` | 0.6, 7 | bloom strength, number of floating lights |
| `-reach F`, `-delay F` | 7, 0.03 | how far (towers) and how fast (s per tower) the picture radiates |
| `-dsize F`, `-zoom F` | 0.72, 1 | display size (static camera), drift camera distance |
| `-boot S` | 4 | seconds of boot animation before the LEDs take over |
| `-nofiller` | | only the display, no towers around it |

The grid and wiring options (`-rows`, `-lcols`, ...) apply to every viewer.

## The Super Game Boy viewer

The billboard LEDs on a Game Boy screen inside a Super Game Boy border, as if the cab's
billboard were a Game Boy game running on a SNES. The 11 × 10 LEDs are 12 × 12 tiles on the
Game Boy's real 160 × 144 pixel grid, in the 256 × 224 SNES picture, scaled up by a whole
number and drawn through the same composite and CRT look as the towers viewer.

Colours (switchable): **GREEN** (four shades of green with ordered dithering, by how light
each LED looks), **GBC** (15-bit Game Boy Color) and **GBC LCD** (the same through the
washed-out colours of the GBC screen). Auto exposure lifts dim scenes (up to 4×).

### The border and the boot animation

`billboard.exe` has our own parody border built in: the Super Game Boy border reading
**"SEGA CHUNITHM X-Verse-X"** (`sgb/border_chuni.png`). With just the exe that's what you
get, without a boot animation.

The original border and the boot animation are Nintendo's, so they're not in this repo or
the exe: you supply them. Look for the sprite sheet **"Border #02 & #03, and Intro (NTSC)"**
of the Super Game Boy (830 × 2328 pixels), then cut the files out of it:

```sh
python3 sgb/make_assets.py "SHEET.png" out/             # the original border and boot
python3 sgb/make_assets.py "SHEET.png" out/ --parody    # the boot for the built-in border
```

(needs Pillow, and numpy for `--parody`) and put them next to `billboard.exe`:

- `border.png` is used instead of the built-in border if it's there (unless the menu's
  BORDER is set to BUILT-IN, or `-builtin`). Any border works if it's 256 pixels wide (or
  512, 768, ...): the screen hole is found by itself.
- `intro.png` is the boot animation. It plays only if its last picture is the border in
  use, so the original boot goes with the original border and the `--parody` one with the
  built-in border (`--parody` also writes the built-in border as `border.png`, which you can
  leave out).

### Setup

Pick it with VIEWER in the menu, or `-viewer sgb`. Put `border.png` / `intro.png`, if you
made them, next to `billboard.exe` in the game's `bin` folder.

The screen stays off while the game loads. With the first LEDs that aren't all dark the CRT
turns on (a line opening up to the full picture) and the boot animation, if there is one,
plays with the real Super Game Boy's timing (7.4 s), then the billboard takes over. When the game closes it
fades to black and is off again, so the next start boots again.

### Menu

The menu has the colours, auto exposure, brightness, pixel aspect, border, background, the
CRT look and its resolution, every CRT and composite effect and the boot animation.

### Options

`billboard.exe -help sgb` lists them.

| Option | Default | |
|---|---|---|
| `-color X` | gbc | `green`, `gbc` or `lcd` |
| `-noauto` / `-auto` | on | auto exposure |
| `-gain F` | 10 | brightness, as for the billboard viewer |
| `-par` / `-square` | square | 8:7 SNES pixel aspect |
| `-extend` / `-letterbox` | extend | fill the screen around the picture with the border's outer colour, or black |
| `-nocrt` / `-crt` | on | the CRT and composite look (off: sharp pixels) |
| `-res X` | lines | where the CRT runs: `native`, `quarter` (half width and height) or `lines` (the SNES's 224 lines, one scanline each, 240p) |
| `-scan N` `-bleed N` `-ring N` `-crawl N` `-noise N` `-persist N` `-halo N` `-conv N` | 2 2 2 1 1 1 2 1 | as for the towers viewer |
| `-interlace N`, `-lsize N`, `-bloom F` | 1, 1, 0.4 | as for the towers viewer (no interlace in `lines`) |
| `-noboot` | on | no boot animation |
| `-builtin` / `-fileborder` | file | the built-in border even if there's a `border.png` |
| `-border FILE`, `-intro FILE` | next to the exe | other pictures |

## The Windows XP viewer

A Windows XP desktop with one window showing the billboard: **Notepad** with the LEDs as
text art (two characters by two lines per LED, in block characters `░▒▓█` or plain ASCII
` .:-=+*#%@`, by how light each LED looks; for the blocks, the one whose ink looks as dark
as the LED looks bright), or **Paint** with each LED drawn on the canvas in its colour,
aliased the way Paint draws: ellipses, or the billboard viewer's shapes (billboard pills,
square, fill, their flat versions, dots; fill takes Paint's whole workspace), on a black or
white canvas. The canvas (or Notepad's text) is in the middle of the screen, or the window
is (CENTRE).
Bliss behind it, the taskbar with the window's button and a running clock, the Recycle Bin.

When the game starts it **boots like XP** (BOOT ANIMATION): the boot screen with its running
bar, the Welcome screen with the account (picked, "loading your personal settings"), the big
"Welcome", a second of the desktop with just the taskbar and the Recycle Bin, then the
window, all in BOOT LENGTH seconds (5 by default, 2 to 30). When the game goes away it logs
off, saves the settings and shuts down, in half that time; if the game comes back meanwhile,
it's back on the desktop. The account is Administrator with the chess picture unless you say
otherwise: the name with `-user NAME` or `user=NAME` in billboard.ini's `[xp]` section
(letters A–Z, Polish ones, digits and punctuation; a long name gets "..." like on XP), the
picture with `-picture` or USER PICTURE in the menu (any of XP's 23 plus the guest's, or
RANDOM: a new one each boot). With BOOT ANIMATION off, it fades in and out like the other
viewers.

Everything is drawn from XP's own files the way XP draws it: the Luna theme's bitmaps with
the sizing rules from its `NormalBlue.ini`, XP's fonts without smoothing, and the layout
checked pixel by pixel against native XP screenshots (the boot screen, the Welcome screen and
the shutdown screen too). SCALE:

- **2X**: the desktop at half the screen's size, scaled up with sharp pixels (a 960 × 540
  desktop on a 1080p screen)
- **1X BIG WINDOW**: the desktop at the screen's size, the window's contents twice as big
  (Notepad's font, Paint's canvas): only XP itself gets smaller
- **1X**: everything at the screen's size

Where the window doesn't fit, it takes the next one down (2X needs about 1000 lines for
Paint).

### Setup

The pictures are Microsoft's, so they're not in this repo or the exe: you make them from
your own Windows XP CD (an `.iso` works, or a folder with the files, from the CD's `I386`
or from an installed XP). XP CD images can be found at [winiso.pl](https://winiso.pl); this
was made and tested with the Polish Windows XP Professional SP3 one.

```sh
python3 xp/make_assets.py "WINXP.iso" out/ --bliss
```

(needs Pillow and numpy; on macOS and Windows 10+ `tar` expands the CD's compressed files)
and put `xp.png`, plus a wallpaper as `bliss.jpg`, next to `billboard.exe`. `--bliss` writes
the CD's own 800 × 600 Bliss; a bigger one (e.g. a 3840 × 2160 one: find it yourself ;) as
JPEG or PNG) looks better, especially at 1X: it only costs a moment when the viewer starts
or the scale changes. The texts (window titles, menus, "Start", the Recycle Bin, the clock's
format) come from the files, so a Polish XP gives a Polish desktop, an English one an
English desktop. The boot needs a `xp.png` made with this version of the script (an older
one just fades in).

Without `xp.png` there's only the wallpaper (or XP's plain blue) with Paint's canvas on it.

### Keys and menu

`0` switches Notepad / Paint, `9` the next text style (Notepad) or shape (Paint); both are
saved right away. The menu has the window, the text style, the shapes, the canvas, the
scale, what's centred, the brightness, the boot animation, its length and the account's
picture.

### Options

`billboard.exe -help xp` lists them.

| Option | Default | |
|---|---|---|
| `-app X` | notepad | `notepad` or `paint` |
| `-text X` | blocks | Notepad: `blocks` or `ascii` |
| `-shape X` | ellipse | Paint: `ellipse`, `billboard`, `square`, `fill`, `billboard-flat`, `square-flat`, `fill-flat`, `dots` |
| `-canvas X` | black | Paint: `black` or `white` |
| `-scale X` | 2 | `2`, `1big` (1X BIG WINDOW) or `1` |
| `-centre X` | contents | `contents` (the canvas / text in the middle) or `window` |
| `-gain F` | 10 | brightness, as for the billboard viewer |
| `-xp DIR` | next to the exe | the folder with `xp.png` and `bliss.jpg` |
| `-clock HH:MM` | the real time | a fixed time on the clock |
| `-noboot` | boot | no XP boot and shutdown screens: fade in and out |
| `-bootlen S` | 5 | the boot's length in seconds (2 to 30); the shutdown takes half |
| `-user NAME` | Administrator | the account's name (also `user=NAME` in the ini) |
| `-picture X` | chess | the account's picture: `random`, `airplane`, `astronaut`, `beach`, `butterfly`, `car`, `cat`, `chess`, `dirtbike`, `dog`, `drip`, `duck`, `fish`, `frog`, `guitar`, `horses`, `kick`, `liftoff`, `palmtree`, `pinkflower`, `redflower`, `skater`, `snowflake`, `soccer`, `guest` |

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
- while the screen is black it only waits for LEDs;
- the billboard viewer renders only when the LEDs change (about 17 updates/s at most), and
  only the panel area is redrawn and uploaded;
- the towers and sgb viewers draw on the GPU at 60 fps (vsynced); the CPU part is well
  under 1 ms;
- the xp viewer, like the billboard one, draws only what changed (the window's contents
  when the LEDs change, the clock once a minute) and uploads just that: about 0.4 ms per
  update at 1080p on an Apple M-series CPU.

At 1080p the billboard viewer's rendering takes about 0.7 ms (billboard) to 2 ms (fill) per
update on an Apple M-series CPU, i.e. a few percent of one core; expect a few times that on
older PCs.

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
| `billboard.exe` | the viewer, all viewers in one |
| `fakepipe.exe` | stands in for segatools' pipe (test pattern), to try the viewer without the game |
| `test_decode` | decoder test, run by the build |
| `bench` | billboard renderer benchmark on a recording |
| `view_rec` | renders a recording through any viewer, with the same OpenGL code, to PNGs or raw video (macOS only) |
| `macview` | macOS preview (macOS only) |

Building on Windows works with the same zig commands:

```bat
zig cc -target x86_64-windows-gnu -O2 -s -Wl,--subsystem,windows -o billboard.exe src\main.c -luser32 -lgdi32 -lshell32 -lopengl32 -lgdiplus -lws2_32
```

### Source

| File | |
|---|---|
| `src/main.c` | `billboard.exe`: the viewers, help, picture loading |
| `src/front_win.h` | the Windows side: pipe reader, monitors and window, keys, ini file, render thread, frame pacing |
| `src/host.h` | runs the viewers: menu with VIEWER, switching, options, ini sections |
| `src/viewer.h` | what a viewer is (init / menu / update / render / free) |
| `src/menu.h` | the settings menu engine |
| `src/crt_gl.h` | the shared OpenGL chain: composite video, persistence, bloom, CRT, power-on, menu drawing |
| `src/power.h` | screen on / off and fade |
| `src/bb_viewer.h` | the billboard viewer |
| `src/decode.h` | packet decoder / encoder |
| `src/render.h` | the billboard renderer, options, presets and keys (also used by macview) |
| `src/fakepipe.c` | fake segatools pipe |
| `src/test_decode.c` | decoder fuzz test |
| `tools/` | macOS preview, recorder, recording renderer, benchmark |
| `towers/towers.h` | the towers scene: field, radiating, camera, boot sequence, options |
| `towers/tw_gl.h` | its OpenGL drawing (haze, towers, lights) |
| `towers/tw_viewer.h` | the towers viewer: menu, keys |
| `sgb/sgb.h` | the SNES picture: tiles, colours, auto exposure, border, boot timing |
| `sgb/sgb_gl.h` | its OpenGL drawing (picture, placement) |
| `sgb/sgb_viewer.h` | the Super Game Boy viewer: menu, picture files |
| `sgb/make_assets.py` | cuts `border.png` and `intro.png` out of the sprite sheet |
| `sgb/border_chuni.png` | the SEGA CHUNITHM X-Verse-X parody border, built into the exe |
| `sgb/border_chuni.h` | the same, as data for the exe (made by `sgb/embed_border.py`) |
| `xp/xp_viewer.h` | the Windows XP viewer: the desktop from `xp.png`, Notepad's text, Paint's shapes, the clock, booting and shutting down |
| `xp/make_assets.py` | makes `xp.png` from a Windows XP CD: the Luna theme, fonts, icons, texts, the boot and Welcome screens, the account pictures |

## Developing without the cab

`billboard.exe -udp HOST:PORT` mirrors the frames over UDP, so the look can be worked on
from another machine:

```sh
out/macview                           # live preview on udp/47620 (same renderer as the exe)
tools/udprec.py rec/session.bin       # record frames to a file
out/macview -replay rec/session.bin   # replay a recording, looping
tools/udpview.py                      # terminal preview, no build needed
```

macview takes the same look options and keys as the exe, plus `-from S` / `-to S` (replay
range), space (pause), left / right (seek 10 s, shift: 60 s) and `-snap FILE.png` (saves the
rendered frame about once a second).

`view_rec` renders the same recordings through any viewer with the exe's own OpenGL code:

```sh
out/view_rec rec/session.bin out.png 1920 1080 -preset fill 484 694     # billboard, chosen moments
out/view_rec rec/session.bin out.png 1920 1080 -viewer towers 480 540   # PNG contact sheet
out/view_rec rec/session.bin - 1920 1080 -viewer towers -video 440 470 30 | \
    ffmpeg -f rawvideo -pix_fmt bgr0 -s 1920x1080 -r 30 -i - out.mp4
out/view_rec rec/session.bin - 1920 1080 -viewer towers -connect 3 -video 0 15 30 | ...   # black, power-on, boot, live
out/view_rec rec/session.bin out.png 1920 1080 -viewer sgb -keys enter,down 480   # with the menu open
out/view_rec rec/session.bin - 1920 1080 -viewer towers -keyat 442 enter,right -video 440 450 30 | ...  # switch viewers
out/view_rec rec/session.bin out.png 1920 1080 -viewer xp -xp out -clock 21:37 -app paint 484
out/view_rec rec/session.bin - 1920 1080 -viewer xp -xp out -connect 1 -poweroff 20 -video 0 25 30 | ...  # boot, shutdown
out/view_rec rec/session.bin - 1920 1080 -viewer towers -bench 450 300   # frame time
```

It takes the same options as the exe, plus `-poweron T` (the CRT power-on or xp's boot at
time T), `-poweroff T` (the game goes away at time T: xp shuts down),
`-intro FILE START` and `-crop` for the sgb viewer. The xp viewer needs `-xp DIR` here (the
tools have no exe folder).

A recording is a series of packets: float64 little-endian Unix time, uint16 little-endian
length, then the packet (`board`, RGB bytes).

### Recording a session from the game

1. On the machine that records (any PC with Python 3, or the cab PC itself), start the
   recorder (from the repo folder, after making a `rec` folder: it's not in the repo). It
   listens on UDP port 47620 (allow it through the firewall if asked) and appends to the
   file, so use a new file for each session:

   ```sh
   python3 tools/udprec.py rec/session.bin
   ```

2. On the cab, add `-udp` to the viewer's line in `launch.bat`, with the recording
   machine's address (`127.0.0.1` if it's the cab PC itself):

   ```bat
   start "" billboard.exe -udp 192.168.1.50:47620
   ```

3. Start the game and play. Every 2 s the recorder prints how many packets it got per
   board; if they stay at 0, check the address and the firewall.
4. Stop the recorder with Ctrl+C. Take `-udp` out of `launch.bat` again when you're done.

The file grows about 0.5 MB a minute. In `view_rec`, times are seconds since its first
packet.

## Writing a viewer

A viewer is one C header that defines a `const struct viewer` (`src/viewer.h` documents
every field). Good ones to start from: `src/bb_viewer.h` (a CPU picture, redrawn only when
the LEDs change) and `sgb/sgb_viewer.h` or `towers/tw_viewer.h` (drawn on the GPU at 60 fps).

1. Put it in its own folder, e.g. `mine/mine_viewer.h`, defining `vw_mine`.
2. Add it to the `viewers[]` lists in `src/main.c` and `tools/view_rec.c` (that order is the
   VIEWER menu's). If it has its own clocks (a boot animation), set them in view_rec's
   `set_clocks` so stills and videos can jump to any moment.
3. Give it a section in this README and its files in the Source table.

Things to know:

- **Config**: a plain struct with its defaults, holding a `struct render_cfg` (the LED
  wiring and the brightness; `grid_off` says where). `render_parse_opt` takes the shared
  options, `render_led_pos` gives each LED's place in the grid. The LED values are dim (see
  [Brightness](#brightness)): multiply them by the gain.
- **Menu and ini** come for free: each `menu_item` names its ini key and its config field.
  Write labels in capitals: the menu font has only A–Z, 0–9 and `-.,<>:/+%()?!=`. Text
  settings the menu can't hold go through `ini_load` / `ini_save`.
- **`init` runs for every viewer** at start, not just the chosen one, so only `svc->warn`
  about missing files when the user asked for them (e.g. with an option).
- **Power**: use `src/power.h` (`power_tick` in `update`, black while `off`, fading out with
  `fade`); `power_off` turns the screen black at once.
- **Performance**: the game must never lose a frame. Return `VW_IDLE` from `update` when
  nothing moves and `VW_NOSWAP` when the picture on screen is still right; redraw and upload
  only what changed. OpenGL 2.1 only; `src/crt_gl.h` has the shared CRT chain for the CRT
  look.
- **No OS calls** in the viewer: the same header builds into `billboard.exe` and `view_rec`.
  Files come through `svc` (`svc->dir` is the exe's folder, `svc->read_picture` reads PNG,
  BMP, GIF or JPEG).
- **Copyrighted pictures** never go in the repo or the exe: read them from next to the exe,
  made by a `make_assets.py` from the user's own copy, like sgb and xp do.

To try it: on Windows, `fakepipe.exe` and `billboard.exe -window -viewer mine`; on macOS,
`view_rec` renders a recording through it (see above). Recordings (`rec/`) aren't in the
repo: record your own (see [Recording a session from the game](#recording-a-session-from-the-game)).

## License

[Unlicense](LICENSE): public domain, do whatever you like with it.
