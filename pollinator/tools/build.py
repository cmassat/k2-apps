#!/usr/bin/env python3
"""Build the Pollinator receiver for the K2/Core2x."""

import argparse
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
START = 0x2000


def run(*arguments):
    subprocess.run(arguments, check=True, cwd=ROOT)


def pgz_word(value):
    return value.to_bytes(3, "little")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=6502)
    parser.add_argument("--sd-slot", choices=("external", "internal"), default="external")
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error("--port must be between 1 and 65535")

    output = ROOT / "build"
    output.mkdir(exist_ok=True)
    (output / "server_config.h").write_text(f'#define SERVER_PORT "{args.port}"\n')
    sources = ("src/main.c", "src/wizfi.c", "src/sd.c", "src/storage.c",
               "src/fatfs/ff.c", "src/fatfs/ffunicode.c")
    objects = []
    for source in sources:
        assembly = output / (Path(source).stem + ".s")
        obj = assembly.with_suffix(".o")
        # Limit inlining to leave room below the bank-zero stack.
        flags = ("-Ors",)
        if source.endswith("/ff.c"):
            flags += ("-D", "POLLINATOR_FATFS")
        run("cc65", "-t", "none", *flags, "-I", str(output), "-o", str(assembly), source)
        run("ca65", "-t", "none", "-o", str(obj), str(assembly))
        objects.append(str(obj))
    hardware = output / "hardware.o"
    run("ca65", "-t", "none", "-D", f"SD_SLOT={int(args.sd_slot == 'internal')}",
        "-o", str(hardware), "src/hardware.s")

    image = output / "pollinator.bin"
    run("cl65", "-t", "none", "-C", "src/k2.cfg", "-m", str(output / "pollinator.map"),
        "-Ln", str(output / "pollinator.lbl"), "-o", str(image), str(hardware), *objects)

    code = image.read_bytes()
    pgz = output / "pollinator.pgz"
    pgz.write_bytes(b"Z" + pgz_word(START) + pgz_word(len(code)) + code
                    + pgz_word(START) + pgz_word(0))
    print(f"{pgz.relative_to(ROOT)} ({len(code):,} bytes, {args.sd_slot} SD, "
          f"listening on TCP port {args.port})")


if __name__ == "__main__":
    main()
