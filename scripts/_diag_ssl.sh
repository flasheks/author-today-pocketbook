#!/usr/bin/env bash
# Why does -Bstatic -lssl pick the shared object? Inspect the archives.
set -uo pipefail
S="${SDK:-$HOME/pbsdk/SDK-B288}/usr/arm-obreey-linux-gnueabi/sysroot"
for f in "$S/usr/lib/libssl.a" "$S/usr/lib/libcrypto.a" "$S/usr/lib/libz.a" "$S/usr/lib/libcares.a"; do
    echo "== $f"
    ls -l "$f"
    head -c 64 "$f" | cat -v | head -2
    file "$f"
    nm -A "$f" 2>/dev/null | grep -c ' SSL_get_error' | sed 's/^/   SSL_get_error defined: /'
done
echo "== ls -l of shared ssl"
ls -l "$S"/usr/lib/libssl.so* 2>/dev/null
