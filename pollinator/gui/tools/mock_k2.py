#!/usr/bin/env python3
"""Mock Pollinator K2 receiver for testing pollinator-gui's sender.

Speaks the same wire protocol as the real POLLIN36.PGZ receiver, including
the duplicate block tokens the real K2 emits. Usage:

    python3 tools/mock_k2.py PORT [--fail]

Exits 0 when a file transfer completes and verifies, 1 otherwise.
"""

import argparse
import socket
import struct
import sys
import zlib

BLOCK_SIZE = 16384


def recv_exact(peer, n):
    data = b""
    while len(data) < n:
        chunk = peer.recv(n - len(data))
        if not chunk:
            raise RuntimeError("sender disconnected")
        data += chunk
    return data


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("port", type=int)
    parser.add_argument("--fail", action="store_true",
                        help="report a failure after the CRC instead of success")
    args = parser.parse_args()

    server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind(("127.0.0.1", args.port))
    server.listen(1)
    server.settimeout(30)  # don't hang forever if no sender ever connects
    print("listening", flush=True)
    try:
        peer, _ = server.accept()
    except socket.timeout:
        print("no sender connected within 30s", file=sys.stderr, flush=True)
        server.close()
        return 1

    try:
        if recv_exact(peer, 1) != b"?":
            raise RuntimeError("expected '?'")
        peer.sendall(b"H")

        header = recv_exact(peer, 10)
        magic, size, namelen = struct.unpack("<4sIH", header)
        if magic != b"P6FT":
            raise RuntimeError(f"bad magic {magic!r}")
        peer.sendall(b"F")

        name_bytes = recv_exact(peer, namelen)
        name = name_bytes.decode("utf-8")
        print(f"receiving {name} ({size} bytes)", flush=True)

        crc = zlib.crc32(name_bytes, zlib.crc32(header))
        previous = None
        for index in range((size + BLOCK_SIZE - 1) // BLOCK_SIZE):
            token = b"n" if index & 1 else b"N"
            peer.sendall(token)
            if index == 0:
                peer.sendall(token)  # duplicate, like the real K2
            block = recv_exact(peer, min(BLOCK_SIZE, size - index * BLOCK_SIZE))
            crc = zlib.crc32(block, crc)
            previous = token
        peer.sendall(b"C")

        sent_crc = struct.unpack("<I", recv_exact(peer, 4))[0]
        if sent_crc != crc:
            raise RuntimeError(f"CRC mismatch: got {sent_crc:#x}, want {crc:#x}")
        print("CRC OK", flush=True)

        # SD readback phase: heartbeats, then the result.
        for _ in range(3):
            peer.sendall(b"V")
            if recv_exact(peer, 1) != b"A":
                raise RuntimeError("missing heartbeat acknowledgment")
        peer.sendall(b"E" if args.fail else b"K")
        if recv_exact(peer, 1) != b"A":
            raise RuntimeError("missing result acknowledgment")
        print("FAIL" if args.fail else "VERIFIED", flush=True)
        return 1 if args.fail else 0
    except RuntimeError as error:
        print(f"mock failed: {error}", file=sys.stderr, flush=True)
        return 1
    finally:
        peer.close()
        server.close()


if __name__ == "__main__":
    sys.exit(main())
