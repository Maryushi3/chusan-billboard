#!/bin/sh
# Builds everything into out/:
#   Windows (cross-compiled with zig cc): billboard.exe, fakepipe.exe
#   host tools (cc): test_decode (run right away), render_rec, bench, and macview on macOS
# Set ZIG=/path/to/zig if zig isn't on PATH (zig 0.13 or newer).
set -eu
cd "$(dirname "$0")"
ZIG="${ZIG:-zig}"
mkdir -p out
TARGET=x86_64-windows-gnu
FLAGS="-O2 -Wall -Wextra -s"

"$ZIG" cc -target $TARGET $FLAGS -Wl,--subsystem,windows -o out/billboard.exe src/billboard.c \
    -luser32 -lgdi32 -lshell32 -lws2_32
"$ZIG" cc -target $TARGET $FLAGS -o out/fakepipe.exe src/fakepipe.c

# host tools: decoder test (run now), recording -> PNG renderer, renderer benchmark
cc -O1 -Wall -Wextra -o out/test_decode src/test_decode.c
./out/test_decode
cc -O2 -Wall -Wextra -o out/render_rec tools/render_rec.c -lz -lm
cc -O2 -Wall -Wextra -o out/bench tools/bench.c -lm

# macOS preview (live from `billboard.exe -udp`, or replaying a recording)
if [ "$(uname)" = Darwin ]; then
    cc -O2 -Wall -Wextra -fobjc-arc -o out/macview tools/macview.m -framework Cocoa -framework ImageIO -lm
fi
ls -l out/
