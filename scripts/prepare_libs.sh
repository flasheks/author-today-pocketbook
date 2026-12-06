#!/usr/bin/env bash
# Copies the shared libraries the portable build needs into build/portable-libs.
# They are installed to /mnt/ext1/system/lib/author.today, which the binary has in
# its rpath, so firmware 6.10 does not have to provide matching libssl/libcrypto.
set -euo pipefail
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
DEST="$ROOT/build/portable-libs"

mkdir -p "$DEST"
rm -f "$DEST"/*.so*

copy() {
    local src="$1" name="$2"
    if [ ! -f "$src" ]; then
        echo "missing: $src" >&2
        exit 1
    fi
    cp -f "$src" "$DEST/$name"
    echo "  $name  ($(stat -c%s "$DEST/$name") bytes)"
}

echo ">> portable libs -> $DEST"
copy "$SYSROOT/usr/lib/libssl.so.1.0.0" "libssl.so.1.0.0"
copy "$SYSROOT/usr/lib/libcrypto.so.1.0.0" "libcrypto.so.1.0.0"

# Our OpenSSL has PocketBook's /ebrmain CA path compiled in; ship a Mozilla bundle.
CA_SRC=""
for candidate in /etc/ssl/certs/ca-certificates.crt /etc/ssl/cert.pem \
                 "$SYSROOT/ebrmain/share/ssl/certs/ca-certificates.crt"; do
    if [ -f "$candidate" ]; then CA_SRC="$candidate"; break; fi
done
if [ -n "$CA_SRC" ]; then
    cp -f "$CA_SRC" "$DEST/ca-bundle.crt"
    echo "  ca-bundle.crt  ($(stat -c%s "$DEST/ca-bundle.crt") bytes, from $CA_SRC)"
else
    echo "warning: no CA bundle found on this machine" >&2
fi

# The home screen logo (the site's own mark) goes next to the libraries.
LOGO="$ROOT/assets/author.today-logo.png"
if [ -f "$LOGO" ]; then
    cp -f "$LOGO" "$DEST/logo.png"
    echo "  logo.png  ($(stat -c%s "$DEST/logo.png") bytes)"
else
    echo "warning: assets/author.today-logo.png missing" >&2
fi