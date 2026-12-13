#!/usr/bin/env python3
"""UDP relay that simulates a bad internet path between Blobby clients and a server.

  python3 lagproxy.py --listen 1250 --server 127.0.0.1:1240 --delay 40 --jitter 15 --loss 1

--delay is one way (ms), so 40 gives roughly 80 ms ping. Jitter is random extra
delay per packet (0..jitter ms); packets are never reordered, like most real paths.
--loss drops that percentage of packets in each direction.

Blobby's RakNet learns the server's real port during the handshake and then
sends straight to it, so the relay must use the same port as the server, on
another address (e.g. relay on 127.0.0.1:1240, server bound to 127.0.0.2:1240).
"""
import argparse, heapq, random, select, socket, time

ap = argparse.ArgumentParser()
ap.add_argument("--bind", default="0.0.0.0")
ap.add_argument("--listen", type=int, default=1250)
ap.add_argument("--server", default="127.0.0.1:1240")
ap.add_argument("--delay", type=float, default=40)
ap.add_argument("--jitter", type=float, default=15)
ap.add_argument("--loss", type=float, default=1)
a = ap.parse_args()
host, port = a.server.rsplit(":", 1)
server = (host, int(port))

front = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
front.bind((a.bind, a.listen))
upstream = {}      # client addr -> socket towards the server
owner = {}         # upstream socket -> client addr
queue = []         # (due, seq, socket, data, addr)
last_due = {}      # direction -> last delivery time, keeps packets in order
seq = 0

def schedule(sock, data, addr, direction):
    global seq
    if random.random() * 100 < a.loss:
        return
    due = time.monotonic() + (a.delay + random.random() * a.jitter) / 1000
    due = max(due, last_due.get(direction, 0))
    last_due[direction] = due
    seq += 1
    heapq.heappush(queue, (due, seq, sock, data, addr))

while True:
    timeout = max(0, queue[0][0] - time.monotonic()) if queue else 1
    ready, _, _ = select.select([front, *owner], [], [], timeout)
    for s in ready:
        data, addr = s.recvfrom(65535)
        if s is front:
            up = upstream.get(addr)
            if up is None:
                up = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
                up.bind(("127.0.0.1", 0))
                upstream[addr], owner[up] = up, addr
            schedule(up, data, server, ("up", addr))
        else:
            schedule(front, data, owner[s], ("down", owner[s]))
    now = time.monotonic()
    while queue and queue[0][0] <= now:
        _, _, sock, data, addr = heapq.heappop(queue)
        sock.sendto(data, addr)
