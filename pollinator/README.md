# Pollinator

Pollinator sends a file from a PC to a Wildbits K2 running Core2x with a
WizFi360 module. The K2 receives batches into flat extended SRAM and writes
them to a temporary file on a FAT32 SD card. It verifies the complete file
before publishing its name. If that name is already on the card, the verified
file replaces it.

## Build and transfer

1. Join your Wi-Fi network with Wiznet2x and save the connection on the
   WizFi360. In Wiznet2x, press **F1**, then **1** to view available networks.
   Select your router and enter its password. Put the K2 and PC on the same
   trusted LAN. The transfer uses plain TCP on port 6502 by default.
2. Insert a FAT32 SDHC or SDXC card. Build the K2 program with Python 3 and
   the cc65 toolchain on your PATH.

   ```sh
   python3 tools/build.py
   ```

   The build writes `build/pollinator.pgz`. It targets the **external** SD
   slot. For the **internal** slot, add `--sd-slot internal`. To use a
   different TCP port, specify `--port` for the build and the sender.

3. Install and launch Pollinator on the K2. Wait for `READY TO RECEIVE A FILE`
   and use the IPv4 address shown below the Wi-Fi network name. If the
   screen shows `192.168.1.42:6502`, run this on the PC:

   ```sh
   python3 tools/send.py 192.168.1.42 ./example.bin
   ```

   The sender preserves long filenames, spaces, and case. To choose a
   different destination name, add `--name "My Example File.bin"`. FAT32
   allows up to 255 UTF-16 code units in a filename and up to **4 GiB minus
   1 byte** per file, subject to free space on the card.
   Launch `POLLIN36.PGZ` and check the `POLLINATOR 3.6` title to confirm
   you are running the current receiver. Use the updated `tools/send.py`
   so the PC waits for the K2 to request the header.
   Once the K2 shows `SAVED AND VERIFIED` and `READY FOR ANOTHER FILE`,
   run the sender again for the next file. Pollinator refreshes its
   displayed Wi-Fi address while idle.
   During transfer, `RX` shows the bytes received out of the total.
   `SD SAVED` advances after each 128 KiB SRAM batch is written and synced.
   The PC sender reports bytes sent at the same batch interval.
   `TIME` shows the transfer's elapsed time as hours:minutes:seconds from
   the K2's real-time clock. When the transfer finishes, the K2 shows the
   total `ELAPSED TIME`, including SD verification. The PC sender also
   reports elapsed time with each progress line and at the end.

   If the K2 shows a network name and `JOINED WI-FI. WAITING FOR IPV4.`,
   the radio has joined that network and is still waiting for a usable
   address. `STATION DHCP IS OFF` means the module will need a valid static
   address or DHCP enabled for its station interface.

   If the WizFi360 rejects multi-connection mode, Pollinator restarts the
   module once and retries after it gets a Wi-Fi address. If the K2 shows
   `WI-FI COMMAND FAILED`, the lines below it show the failed command and
   the module's replies to the version, connection mode, and status queries.
   Pollinator retries AT commands when the WizFi360 reports that it is busy.
   If the radio rejects `AT+RST`, power the K2 off and back on before
   launching Pollinator again.

## Desktop GUI sender

Prefer clicking to typing commands? The `gui/` directory holds a small
cross-platform (Windows, Linux, macOS) SDL3 app with a file browser, address
and port fields, and a progress bar. It speaks the same protocol as
`tools/send.py`. See [gui/README.md](gui/README.md) for building it, or run
the prebuilt `gui/build/pollinator-gui` on this machine.

![Pollinator Sender](screenshots/pollinator-gui.png)

## Install on the K2's SD card

Build the PGZ, connect the K2's USB debug port, and run:

```sh
./tools/install.sh /dev/ttyUSB2
```

The installer switches the K2 to FLASH boot and asks the firmware to write
`POLLIN36.PGZ` to its SD-card root. Launch `POLLIN36.PGZ` from the K2's SD launcher
before running the PC sender. FoenixMgr reports when it submits
the copy request. Check that the file appears in the launcher.

The installer uses the sibling `FoenixMgr` checkout and the Core2Test
`build/foenixmgr.ini`. Set `FNXMGR_PATH` to a different `fnxmgr.py`, or
`FNXMGR_CONFIG_DIR` to a directory containing your `foenixmgr.ini`.
The firmware chooses the card that holds the installed PGZ. The build's
`--sd-slot` selects the card that receives transferred files.

## Run from RAM

With the same FoenixMgr configuration used by Core2Test:

```sh
export FOENIXMGR=/home/bill/Development/Wildbits/F256k/Core2Test/build
FNXMGR=/home/bill/Development/Wildbits/F256k/FoenixMgr/FoenixMgr/fnxmgr.py
python3 "$FNXMGR" --port /dev/ttyUSB2 --boot RAM
python3 "$FNXMGR" --port /dev/ttyUSB2 --run-pgz build/pollinator.pgz
```

To return to firmware boot, run `python3 "$FNXMGR" --port /dev/ttyUSB2 --boot FLASH`
with your actual serial port.

## SRAM and SD writes

The receiver sets `SRAM_EN` and reuses the 128 KiB at `$080000–$09FFFF`
through 24-bit addressing. `MOVE_IO` exposes the WizFi360 UART and SD SPI
controllers at their flat addresses. The PC streams up to 16 KiB of payload in paced bursts
on request and waits while the K2 writes each SRAM batch to the card.
The K2 can retry an unanswered data request. The sender ignores repeats of
a request it has already served.
The final CRC32 covers the UTF-8 filename, byte count, and payload.
[Core2x memory map](https://f256wiki.wildbitscomputing.com/index.php/Memory_Management)

The SD path uses bounded SPI operations and checks sector CRCs and the card's
write status. FatFs creates a fresh `POLLINnn.TMP` entry for each transfer.
Pollinator checks the transfer CRC32, then checks the size and CRC32 from
SD readback before renaming the file to the destination. An existing file
with that name is moved aside only after the new copy verifies, then removed
once the new name is in place. If power or the
card is removed during a write or rename, a temporary file may remain.
Inspect the card before reusing it if the receiver reports an SD write,
close, or rename error.

The WizFi360 command sequence follows the supplied v1.1.1.8 AT manual,
including TCP server setup, station IP discovery, and normal-mode +IPD framing. The UART setup follows
the local Wiznet2x example and the SD SPI setup follows the Core2Test SD card
app. The bundled filesystem library is ChaN's FatFs R0.15 with patch 1,
configured for 512-byte sectors and UTF-8 long filenames. The bundled screen font
comes from the Core2Test SD card app.
