# Pollinator transfer protocol

No standard file-transfer protocol is involved (not FTP, XMODEM, or similar).
Pollinator uses its own small protocol over a plain TCP connection on port 6502
(set with `--port` on both the build and the sender). The K2 drives it: it
requests each piece with a one-byte command, and the PC answers. Saving uses
standard FAT32 through ChaN's FatFs library.

The PC side is `tools/send.py`. The K2 side is `src/main.c` (protocol),
`src/wizfi.c` (Wi-Fi module) and `src/storage.c` (SD card).

## Wire protocol

| Step | K2 sends | PC sends |
|---|---|---|
| 1. Hello | | `?` |
| 2. Ask for header | `H` | 10-byte header: `"P6FT"` magic, file size (u32 LE), name length (u16 LE) |
| 3. Ask for filename | `F` | the filename as UTF-8 |
| 4. Ask for data | `N` / `n` (alternating) | the next block of up to 16 KiB |
| 5. Ask for checksum | `C` | CRC32 (u32 LE) |
| 6. Verify heartbeat | `V` (after each batch is read back) | `A` |
| 7. Result | `K` = saved, `E` = failed | `A` (acknowledge) |

- **Flow control:** the PC never sends data until it's asked. The `N`/`n`
  alternation lets the PC tell a new request from a repeat of the last one. If
  the K2 asks again after a lost reply, the sender ignores the duplicate.
- **Pacing:** the PC splits each 16 KiB block into 1 KiB bursts sent 0.1 s
  apart. This keeps the WizFi360's serial link to the K2 from overflowing, and
  it caps throughput at about 10 KB/s.
- **Checksum:** one CRC32 covers the header, the filename and all the data.
- **Errors:** the K2 can send `E` at any step. The PC acknowledges it and
  stops, and the error message appears on the K2's screen.
- **Limits:** the filename must be a valid FAT32 long name (at most 255 UTF-16
  code units, no path). The file can be at most 4 GiB minus 1 byte.

The WizFi360 Wi-Fi module uses its standard AT commands as a TCP server, and
incoming data arrives in its `+IPD` packets. The protocol above runs inside
that TCP stream.

## How the K2 saves the file

1. It creates a new temporary file, `POLLINnn.TMP`, so a half-written transfer
   never takes the real filename.
2. Data collects in 128 KiB batches in extended SRAM (`$080000–$09FFFF`).
   After each batch, the K2 writes it to the SD card and syncs it, then asks
   for more.
3. After the last batch, it compares its own CRC32 with the PC's.
4. It reads the whole file back from the SD card and checks the size and CRC32
   again. This is where the `V` heartbeats come from.
5. Only then does it rename the temporary file to the real name. If a file
   with that name already exists, Pollinator moves the old file to
   `POLLIN.BAK`, publishes the new file, and then deletes the backup. A
   directory with that name is left unchanged.

If power fails or the card is removed during a write or rename, a
`POLLINnn.TMP` file may be left on the card.
