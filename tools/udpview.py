#!/usr/bin/env python3
"""Mac/Linux side of `billboard.exe -udp HOST:PORT`: prints the billboard as a truecolor
terminal grid. Same layout defaults as billboard.exe. Usage: udpview.py [PORT] (default 47620)"""
import socket, sys

ROWS, LCOLS, RCOLS = 10, 5, 6
LSTART_TOP, RSTART_TOP = True, False

def pos(board, i):
    cols, top = (LCOLS, LSTART_TOP) if board == 0 else (RCOLS, RSTART_TOP)
    c, r = divmod(i, ROWS)
    down = (c % 2 == 0) == top
    return (c if board == 0 else LCOLS + c), (r if down else ROWS - 1 - r)

port = int(sys.argv[1]) if len(sys.argv) > 1 else 47620
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind(("0.0.0.0", port))
grid = [[(0, 0, 0)] * (LCOLS + RCOLS) for _ in range(ROWS)]
frames = 0
print(f"listening on udp/{port}\x1b[2J")
while True:
    pkt, addr = s.recvfrom(1024)
    board, rgb = pkt[0], pkt[1:]
    if board > 1:
        continue
    for i in range(ROWS * (LCOLS if board == 0 else RCOLS)):
        x, y = pos(board, i)
        grid[y][x] = tuple(rgb[i * 3:i * 3 + 3])
    frames += 1
    out = ["\x1b[H"]
    for row in grid:
        out.append("".join(f"\x1b[38;2;{r};{g};{b}m⬤ " for r, g, b in row) + "\x1b[0m\n")
    out.append(f"{frames} frames from {addr[0]}\x1b[K\n")
    sys.stdout.write("".join(out)); sys.stdout.flush()
