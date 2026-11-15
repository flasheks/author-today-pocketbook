#!/usr/bin/env bash
# Checks the whole account path against the live author.today with real credentials:
# login -> cookie file -> session check -> library list -> "second app start".
#
# Credentials are never passed on the command line. Put two lines into a file
# (git-ignored `info` by default, see .gitignore) or export AT_LOGIN / AT_PASS:
#
#     you@example.com
#     your-password
#
# Usage:
#   bash scripts/test_account.sh                 # uses ./info
#   bash scripts/test_account.sh /path/to/creds  # any file with the same format
#
# Needs the same libcurl headers as scripts/test_host.sh.
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CURLROOT="${CURLROOT:-$HOME/curldev/root}"
ARCHINC="$CURLROOT/usr/include/x86_64-linux-gnu"
CREDS="${1:-$ROOT/info}"

if [ ! -f "$ARCHINC/curl/curl.h" ]; then
    echo "curl headers not found in $ARCHINC - see the header of scripts/test_host.sh" >&2
    exit 1
fi
if [ -z "${AT_LOGIN:-}" ] && [ ! -f "$CREDS" ]; then
    echo "no credentials: put login/password into $CREDS or export AT_LOGIN/AT_PASS" >&2
    exit 1
fi

OUT="$(mktemp -d)/account_probe"
g++ -std=c++14 -O1 -g -Wall -Wextra -Wno-unused-parameter \
    -I"$ROOT/app/src" -I"$ARCHINC" \
    "$ROOT/tests/account_probe.cpp" \
    "$ROOT/app/src/ata.cpp" "$ROOT/app/src/http.cpp" \
    "$ROOT/app/src/util.cpp" "$ROOT/app/src/config.cpp" "$ROOT/app/src/reader.cpp" \
    -o "$OUT" -l:libcurl.so.4 || exit 1
"$OUT" "$CREDS"
rc=$?
echo "--- debug.log ---"
tail -n 20 "$HOME/at-account-probe/system/author.today/debug.log" 2>/dev/null
exit $rc
