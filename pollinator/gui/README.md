# Pollinator Sender (GUI)

A small cross-platform desktop app for sending files to a Wildbits K2 running
[Pollinator](../README.md). It speaks the same wire protocol as
`tools/send.py`, so either tool works against the same K2 receiver.

Built with SDL3 only — the font is embedded, so there are no runtime assets
and no SDL_ttf dependency.

![Pollinator Sender](../screenshots/pollinator-gui.png)

## What it does

- Browse your PC's folders (double-click or Return opens a directory,
  **UP** goes back, arrow keys / mouse wheel scroll).
- Enter the K2's IP address (shown by Pollinator under the Wi-Fi network
  name) and port (6502 by default).
- Pick a file and press **SEND**. The transfer runs in the background with a
  progress bar; the K2 verifies the file on its SD card before the name is
  published, and the app reports the same result.

Keyboard: **Tab** switches between the address and port fields, **Backspace**
edits them, **Return** sends the selected file (or opens a directory),
**Esc** quits.

## Building

You need CMake (3.16+), a C compiler, and SDL3.

**Linux**

```sh
sudo apt install libsdl3-dev        # or your distro's SDL3 package
cmake -S . -B build && cmake --build build
./build/pollinator-gui
```

**macOS** (Homebrew)

```sh
brew install sdl3 cmake
cmake -S . -B build && cmake --build build
./build/pollinator-gui              # or open the .app bundle in build/
```

**Windows** (with vcpkg in manifest mode or a plain install)

```sh
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build --config Release
build\Release\pollinator-gui.exe
```

Cross-compiling from Linux also works with mingw-w64 plus SDL3 for mingw:

```sh
cmake -S . -B build-win -DCMAKE_SYSTEM_NAME=Windows \
      -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc \
      -DCMAKE_PREFIX_PATH=/usr/x86_64-w64-mingw32/sys-root/mingw
cmake --build build-win
```

Ship `SDL3.dll` (from the mingw `bin/` directory) next to the exe.

On Windows the app builds without a console window; the `--send` mode below
opens its own console so scripted transfers still show progress.

## Command-line mode

For scripts, the same binary works headless, like `tools/send.py`:

```sh
pollinator-gui --send 192.168.68.110 6502 paint.pgz [--name NAME]
```

## Development helpers

- `python3 tools/mkfont.py [font.ttf]` regenerates `src/font_data.h`, the
  embedded 16x32 bitmap font (default source: Liberation Mono). The committed
  header is the source of truth; you only need this to change the font.
- `python3 tools/mock_k2.py PORT` runs a fake K2 receiver on your PC for
  testing the sender end to end without hardware:

  ```sh
  python3 tools/mock_k2.py 6502 &
  ./build/pollinator-gui --send 127.0.0.1 6502 somefile.pgz
  ```

- `pollinator-gui --render-test out.bmp` draws one frame offscreen (software
  renderer) and saves it — handy for checking the layout headlessly.
