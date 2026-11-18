#!/usr/bin/env bash
# Runs the real .app headlessly: ARM binary under qemu-arm with a stub libinkview
# that draws into a framebuffer and saves PNG screenshots.
#
# One-time setup:
#   mkdir -p ~/qemu && cd ~/qemu && apt-get download qemu-user-static
#   dpkg-deb -x qemu-user-static_*.deb root
#
# Usage:
#   bash scripts/run_stub.sh                                # home/login/settings/diagnostics
#   AT_SEED=1 bash scripts/run_stub.sh tests/stub/scenario-library.txt
set -euo pipefail
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
QEMU="${QEMU:-$HOME/qemu/root/usr/bin/qemu-arm-static}"
SCENARIO="${1:-$ROOT/tests/stub/scenario-home.txt}"
STUB="$HOME/at-stub"
SHOTS="${SHOTS:-$HOME/at-shots}"

[ -x "$QEMU" ] || { echo "qemu-arm-static not found at $QEMU - see the header" >&2; exit 1; }

export PATH="$SDK/usr/bin:$PATH"
mkdir -p "$STUB" "$SHOTS"
rm -f "$SHOTS"/*.png

echo ">> building stub libinkview"
# The SDK's host tools need its own libs; do not leak that into the whole script.
LD_LIBRARY_PATH="$SDK/usr/lib" arm-obreey-linux-gnueabi-g++ -std=c++14 -O1 -g -shared -fPIC \
    --sysroot="$SYSROOT" -I"$SYSROOT/usr/local/include" \
    "$ROOT/tests/stub/inkview_stub.cpp" -o "$STUB/libinkview.so"

echo ">> building app"
bash "$ROOT/scripts/build.sh" > /dev/null

rm -rf "$STUB/home"
mkdir -p "$STUB/home"

# Optional seeded state: cached library + one "already downloaded" book.
if [ "${AT_SEED:-}" = "1" ]; then
    mkdir -p "$STUB/home/system/author.today" "$STUB/home/Books/AuthorToday"
    cp "$ROOT/tests/stub/library.tsv" "$STUB/home/system/author.today/library.tsv"
    {
        printf '<?xml version="1.0" encoding="utf-8"?>'
        printf '<FictionBook><body><section><p>seed</p></section></body></FictionBook>\n'
    } > "$STUB/home/Books/AuthorToday/at-b1000001.fb2"
    printf '1000001\t%s/Books/AuthorToday/at-b1000001.fb2\n' "$STUB/home" \
        > "$STUB/home/system/author.today/downloaded.tsv"
    echo ">> seeded library cache (12 works, 1 downloaded)"
fi

echo ">> running under qemu-arm (scenario: $SCENARIO)"
HOME="$STUB/home" AT_SHOTS="$SHOTS" AT_SCENARIO="$SCENARIO" AT_DEBUG=1 \
LD_LIBRARY_PATH="$STUB:$SYSROOT/usr/lib" \
    "$QEMU" -L "$SYSROOT" "$ROOT/build/author.today.app"

echo
echo ">> screenshots:"
ls -1 "$SHOTS"
echo
echo ">> app state:"
find "$STUB/home" -maxdepth 4 -type f | sed "s#$STUB/home#~#"
