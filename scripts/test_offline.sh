#!/usr/bin/env bash
# Offline tests: file naming, download storage, paging math. No network, no device.
# Needs libcurl headers (see scripts/test_host.sh for the one-time setup).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CURLROOT="${CURLROOT:-$HOME/curldev/root}"
ARCHINC="$CURLROOT/usr/include/x86_64-linux-gnu"
if [ ! -f "$ARCHINC/curl/curl.h" ]; then
    echo "curl headers not found in $ARCHINC - see the header of scripts/test_host.sh" >&2
    exit 1
fi

OUT="$(mktemp -d)/test_offline"
g++ -std=c++14 -O1 -g -Wall -Wextra -Wno-unused-parameter \
    -I"$ROOT/app/src" -I"$ARCHINC" \
    "$ROOT/tests/test_offline.cpp" \
    "$ROOT/app/src/ata.cpp" "$ROOT/app/src/http.cpp" \
    "$ROOT/app/src/util.cpp" "$ROOT/app/src/config.cpp" "$ROOT/app/src/reader.cpp" "$ROOT/app/src/fb2.cpp" "$ROOT/app/src/update.cpp" \
    -o "$OUT" -l:libcurl.so.4 -lz -lcrypto
# A zipped FB2 (the site returns a ZIP): the test reads it via AT_FB2_ZIP.
ZIPDIR="$(mktemp -d)"
cp "$ROOT/tests/fixtures/book.fb2" "$ZIPDIR/"
python3 - "$ZIPDIR" <<'PY'
import os, sys, zipfile
base = sys.argv[1]
with zipfile.ZipFile(os.path.join(base, "book.fb2.zip"), "w", zipfile.ZIP_DEFLATED) as zf:
    zf.write(os.path.join(base, "book.fb2"), "book.fb2")
PY
export AT_FB2_ZIP="$ZIPDIR/book.fb2.zip"
export AT_FB2_PLAIN="$ROOT/tests/fixtures/book.fb2"
export AT_TEST_PRIVKEY="$ROOT/tests/fixtures/test-release-private.pem"
export AT_TEST_PUBKEY="$ROOT/tests/fixtures/test-release-public.pem"
export AT_TEST_SIG="$ROOT/tests/fixtures/update-payload.sig"
export AT_TEST_PAYLOAD="$ROOT/tests/fixtures/update-payload.txt"
export AT_TEST_APP="$ROOT/build/author.today.lab.app"
"$OUT"
