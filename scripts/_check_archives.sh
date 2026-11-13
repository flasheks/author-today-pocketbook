#!/usr/bin/env bash
# Reports what each static libcurl archive depends on (ares vs openssl).
set -uo pipefail
S="${SDK:-$HOME/pbsdk/SDK-B288}/usr/arm-obreey-linux-gnueabi/sysroot"
for a in "$S/usr/lib/libcurl.a" "$S/libcurl-openssl/usr/lib/libcurl.a" "$S/libcurl-nspr/usr/lib/libcurl.a"; do
    [ -f "$a" ] || continue
    echo "== $a"
    echo "   undefined ares_*: $(nm -A "$a" 2>/dev/null | grep -c ' U ares_')"
    echo "   undefined SSL_*:  $(nm -A "$a" 2>/dev/null | grep -c ' U SSL_')"
    echo "   undefined PR_*:   $(nm -A "$a" 2>/dev/null | grep -c ' U PR_')"
    echo "   undefined NSS_*:  $(nm -A "$a" 2>/dev/null | grep -c ' U NSS_')"
done
echo "== c-ares archives"
ls -l "$S"/usr/lib/libcares* 2>/dev/null || echo "   none"
