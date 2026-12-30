#!/usr/bin/env python3
"""Send one file to the address shown by Pollinator on the K2."""

import argparse
import ipaddress
import os
import socket
import struct
import sys
import time
import zlib
from pathlib import Path

BLOCK_SIZE = 16384
UART_BURST_SIZE = 1024
UART_BURST_INTERVAL = 0.1
MAX_SIZE = (1 << 32) - 1
DEFAULT_PORT = 6502
PROGRESS_BYTES = 128 * 1024


def encode_name(name):
    if (not name or name.startswith(" ") or name.endswith((" ", "."))
            or any(ord(char) < 32 or ord(char) == 127 or char in '\\/:*?"<>|'
                   for char in name)):
        raise ValueError("destination must be a valid FAT32 filename, without a path")
    if len(name.encode("utf-16-le")) > 2 * 255:
        raise ValueError("destination exceeds the FAT32 filename length limit")
    return name.encode("utf-8")


def format_elapsed(seconds):
    minutes, seconds = divmod(int(seconds), 60)
    hours, minutes = divmod(minutes, 60)
    return f"{hours:02d}:{minutes:02d}:{seconds:02d}"


def acknowledge_result(peer):
    try:
        peer.sendall(b"A")
    except OSError:
        pass


def token_from(peer):
    received = peer.recv(1)
    if received == b"E":
        acknowledge_result(peer)
        raise ValueError("K2 reported a failure. Check its display for details.")
    if not received:
        raise ValueError("K2 disconnected before confirming the file")
    return received


def expect(peer, token, duplicate=None):
    received = token_from(peer)
    while received == duplicate:
        received = token_from(peer)
    if received != token:
        raise ValueError(f"unexpected K2 response {received!r} (expected {token!r})")


def send_payload(peer, block):
    for offset in range(0, len(block), UART_BURST_SIZE):
        if offset:
            time.sleep(UART_BURST_INTERVAL)
        peer.sendall(block[offset:offset + UART_BURST_SIZE])


def send_file(peer, name_bytes, source, size, started):
    header = struct.pack("<4sIH", b"P6FT", size, len(name_bytes))
    peer.settimeout(120)
    try:
        peer.sendall(b"?")
        expect(peer, b"H")
        peer.sendall(header)
        expect(peer, b"F")
    except (ValueError, TimeoutError) as error:
        raise ValueError(
            f"Header handshake failed ({error}). Check that the K2 is running "
            "POLLIN36.PGZ and shows POLLINATOR 3.6."
        ) from error
    peer.sendall(name_bytes)
    crc = zlib.crc32(name_bytes, zlib.crc32(header))
    previous = None
    for index, offset in enumerate(range(0, size, BLOCK_SIZE)):
        token = b"n" if index & 1 else b"N"
        expect(peer, token, previous)
        count = min(BLOCK_SIZE, size - offset)
        block = source.read(count)
        if len(block) != count:
            raise ValueError("source file got shorter during transfer")
        crc = zlib.crc32(block, crc)
        send_payload(peer, block)
        previous = token
        sent = offset + count
        if sent == size or sent % PROGRESS_BYTES == 0:
            elapsed = format_elapsed(time.monotonic() - started)
            print(f"Sent {sent:,} of {size:,} bytes ({elapsed})", flush=True)
    expect(peer, b"C", previous)
    if source.read(1):
        raise ValueError("source file grew during transfer")
    peer.sendall(struct.pack("<I", crc))
    print("Waiting for K2 SD readback", flush=True)
    # Verification emits a heartbeat after each batch, so the socket can
    # remain open for a complete readback even on a large file.
    result = token_from(peer)
    while result == b"V":
        peer.sendall(b"A")
        result = token_from(peer)
    if result != b"K":
        raise ValueError(f"unexpected K2 verification response {result!r}")
    acknowledge_result(peer)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("address", type=ipaddress.IPv4Address, help="K2's displayed IPv4 address")
    parser.add_argument("file", type=Path)
    parser.add_argument("--port", type=int, default=DEFAULT_PORT)
    parser.add_argument("--name", help="destination filename on the SD card")
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error("--port must be between 1 and 65535")
    name = args.name if args.name is not None else args.file.name
    started = None
    try:
        name_bytes = encode_name(name)
        with args.file.open("rb") as source:
            size = os.fstat(source.fileno()).st_size
            if size > MAX_SIZE:
                raise ValueError("file exceeds FAT32's 4 GiB minus 1 byte limit")
            print(f"Sending {name} ({size:,} bytes) to {args.address}:{args.port}", flush=True)
            started = time.monotonic()
            with socket.create_connection((str(args.address), args.port), timeout=10) as peer:
                peer.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                send_file(peer, name_bytes, source, size, started)
        print(f"K2 saved and verified {name} in "
              f"{format_elapsed(time.monotonic() - started)}")
    except (OSError, ValueError) as error:
        print(f"Transfer failed: {error}", file=sys.stderr)
        if started is not None:
            print(f"Elapsed time {format_elapsed(time.monotonic() - started)}",
                  file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        return 130
    return 0


if __name__ == "__main__":
    sys.exit(main())
