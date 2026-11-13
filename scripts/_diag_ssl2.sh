#!/usr/bin/env bash
# Inspect symbols inside the sysroot libssl.a
set -uo pipefail
S="${SDK:-$HOME/pbsdk/SDK-B288}/usr/arm-obreey-linux-gnueabi/sysroot"
echo "== nm head"
nm "$S/usr/lib/libssl.a" 2>&1 | head -10
echo "== symbol counts"
nm "$S/usr/lib/libssl.a" 2>/dev/null | grep -c 'SSL_' | sed 's/^/SSL_* symbols: /'
nm "$S/usr/lib/libssl.a" 2>/dev/null | grep 'SSL_get_error' | head -3
echo "== members"
ar t "$S/usr/lib/libssl.a" 2>/dev/null | head -5
echo "== libcrypto SSL_get_error"
nm "$S/usr/lib/libcrypto.a" 2>/dev/null | grep -c 'SSL_get_error'
