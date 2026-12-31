#!/usr/bin/env python3
#
# Peer for the window scaling test. The server echoes every byte it reads, the
# client sends one byte at a time and counts how many answers arrive in the
# given number of seconds. A restored connection whose window collapsed moves
# a handful of bytes per round trip instead of thousands.

import argparse
import socket
import sys
import time


def serve(addr, port):
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind((addr, port))
    srv.listen(1)
    print("ready", flush=True)
    conn, _ = srv.accept()
    while True:
        data = conn.recv(4096)
        if not data:
            return
        conn.sendall(data)


def measure(addr, port, seconds):
    sk = socket.create_connection((addr, port))
    # A one byte request and a one byte answer, so the peer's advertised
    # window, not the socket buffers, is what limits the transfer.
    sk.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    deadline = time.time() + seconds
    replies = 0
    while time.time() < deadline:
        sk.sendall(b"x")
        if not sk.recv(1):
            break
        replies += 1
    sk.close()
    print(replies)
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("role", choices=["server", "client"])
    ap.add_argument("--addr", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=12345)
    ap.add_argument("--seconds", type=float, default=5.0)
    a = ap.parse_args()
    if a.role == "server":
        serve(a.addr, a.port)
        return 0
    return measure(a.addr, a.port, a.seconds)


if __name__ == "__main__":
    sys.exit(main())
