#!/usr/bin/env python3
"""Records `billboard.exe -udp HOST:PORT` packets to a file for offline analysis/replay.
Usage: udprec.py OUTFILE [PORT]   (default port 47620)
File format, per packet: float64 LE unix time, uint16 LE length, packet ([board, rgb...]).
Prints a one-line status every 2 s (packets per board, rate, sender)."""
import socket, struct, sys, time

out = open(sys.argv[1], "ab", buffering=0)
port = int(sys.argv[2]) if len(sys.argv) > 2 else 47620
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind(("0.0.0.0", port))
s.settimeout(2.0)
counts, last, sender = [0, 0, 0], time.time(), "-"
print(f"recording udp/{port} -> {sys.argv[1]}", flush=True)
while True:
    try:
        pkt, addr = s.recvfrom(1024)
        sender = addr[0]
        out.write(struct.pack("<dH", time.time(), len(pkt)) + pkt)
        if pkt and pkt[0] < 3:
            counts[pkt[0]] += 1
    except socket.timeout:
        pass
    now = time.time()
    if now - last >= 2.0:
        print(f"{time.strftime('%H:%M:%S')} from {sender}: board0={counts[0]} board1={counts[1]} board2={counts[2]}", flush=True)
        last = now
