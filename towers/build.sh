#!/bin/sh
# Builds the towers viewer into out/ (separate from the billboard viewer's build.sh):
#   towers.exe  Windows, cross-compiled with zig cc (0.13 or newer)
#   tw_rec      macOS tool: renders a recording to PNGs / raw video frames with the same
#               OpenGL renderer
# Set ZIG=/path/to/zig if zig isn't on PATH.
set -eu
cd "$(dirname "$0")/.."
ZIG="${ZIG:-zig}"
mkdir -p out
"$ZIG" cc -target x86_64-windows-gnu -O2 -Wall -Wextra -s -Wl,--subsystem,windows -o out/towers.exe \
    towers/towers.c -luser32 -lgdi32 -lshell32 -lopengl32
if [ "$(uname)" = Darwin ]; then
    cc -O2 -Wall -Wextra -o out/tw_rec towers/tw_rec.c -framework OpenGL -lz -lm
fi
ls -l out/towers.exe out/tw_rec 2>/dev/null || true
