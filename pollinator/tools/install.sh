#!/bin/sh
set -eu

usage() {
    echo "Usage: tools/install.sh [/dev/ttyUSB2]"
    echo "Copy the built Pollinator PGZ to the K2's firmware SD card as POLLIN36.PGZ."
}

fail() {
    printf '%s\n' "$*" >&2
    exit 1
}

case "${1:-}" in
    -h|--help) usage; exit 0 ;;
    ""|/dev/*) ;;
    *) usage >&2; exit 2 ;;
esac
[ "$#" -le 1 ] || { usage >&2; exit 2; }

root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
port=${1:-/dev/ttyUSB2}
image="$root/build/pollinator.pgz"
fnxmgr=${FNXMGR_PATH:-"$root/../FoenixMgr/FoenixMgr/fnxmgr.py"}
config=${FNXMGR_CONFIG_DIR:-${FOENIXMGR:-"$root/../Core2Test/build"}}

[ -s "$image" ] || fail "Build the PGZ first with python3 tools/build.py."
for source in "$root"/src/* "$root"/src/fatfs/* "$root/tools/build.py"; do
    if [ -f "$source" ] && [ "$source" -nt "$image" ]; then
        fail "The PGZ is older than ${source##*/}. Rebuild with python3 tools/build.py."
    fi
done
[ -f "$fnxmgr" ] || fail "FoenixMgr missing at $fnxmgr. Set FNXMGR_PATH."
[ -f "$config/foenixmgr.ini" ] || fail "Missing $config/foenixmgr.ini. Set FNXMGR_CONFIG_DIR."
[ -c "$port" ] || fail "Serial device $port is unavailable. Connect the K2 or pass its debug port."

size=$(wc -c < "$image")
[ "$size" -lt 449536 ] || fail "The PGZ exceeds the FoenixMgr COPYFILE size limit."
stage=$(mktemp -d)
target="$stage/POLLIN36.PGZ"
trap 'rm -f "$target"; rmdir "$stage"' 0
cp "$image" "$target"

export FOENIXMGR="$config"
python3 "$fnxmgr" --port "$port" --boot FLASH
python3 "$fnxmgr" --port "$port" --copy "$target"

# COPYFILE completes in firmware after FoenixMgr returns. Use Core2Test's
# settling estimate and keep the debug port idle while the firmware writes.
sleep "$((4 + (size + 4095) / 4096))"
echo "Copy request sent. Launch POLLIN36.PGZ from the K2 SD launcher."
