#!/usr/bin/env bash
# Smoketest: compile a minimal InkView program with the PocketBook SDK toolchain.
set -euo pipefail

SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
export PATH="$SDK/usr/bin:$PATH"
export LD_LIBRARY_PATH="$SDK/usr/lib:${LD_LIBRARY_PATH:-}"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
CXX="${CXX:-arm-obreey-linux-gnueabi-g++}"

echo "SDK = $SDK"
echo "CXX = $CXX ($($CXX --version | head -1))"

work="$(mktemp -d)"
cat > "$work/hello.cpp" <<'EOF'
#include <inkview.h>
static int Handler(int type, int par1, int par2) {
    if (type == EVT_INIT) {
        OpenScreen();
        ClearScreen();
        SetFont(OpenFont(DEFAULTFONT, 40, 1), BLACK);
        DrawString(100, 100, "hello from SDK");
        FullUpdate();
    }
    return 0;
}
int main(int argc, char **argv) {
    InkViewMain(Handler);
    return 0;
}
EOF

$CXX -std=c++14 -O2 -DPLATFORM_FC -fsigned-char \
  -march=armv7-a -mtune=cortex-a8 -mfpu=neon -mfloat-abi=softfp \
  --sysroot="$SYSROOT" \
  -I"$SYSROOT/usr/local/include" \
  "$work/hello.cpp" -o "$work/hello.app" \
  -L"$SYSROOT/usr/local/lib" -L"$SYSROOT/usr/lib" -linkview

file "$work/hello.app"
ls -l "$work/hello.app"
readelf -d "$work/hello.app" | grep -E 'NEEDED|SONAME' || true
echo OK
