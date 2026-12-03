#!/bin/sh
# Builds the Super Game Boy viewer into out/ (separate from the other build scripts):
#   sgb.exe   Windows, cross-compiled with zig cc (0.13 or newer)
#   sgb_rec   macOS tool: renders a recording to PNGs / raw video frames with the same
#             OpenGL renderer
# Set ZIG=/path/to/zig if zig isn't on PATH.
set -eu
cd "$(dirname "$0")/.."
ZIG="${ZIG:-zig}"
mkdir -p out
"$ZIG" cc -target x86_64-windows-gnu -O2 -Wall -Wextra -s -Wl,--subsystem,windows -o out/sgb.exe \
    sgb/sgb.c -luser32 -lgdi32 -lshell32 -lopengl32 -lgdiplus
if [ "$(uname)" = Darwin ]; then
    cc -O2 -Wall -Wextra -o out/sgb_rec sgb/sgb_rec.c -framework OpenGL -framework ApplicationServices \
        -framework ImageIO -lz -lm
fi
ls -l out/sgb.exe out/sgb_rec 2>/dev/null || true
