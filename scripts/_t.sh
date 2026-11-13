set -uo pipefail
SDK="${SDK:-$HOME/pbsdk/SDK-B288}"
export PATH="$SDK/usr/bin:$PATH"
export LD_LIBRARY_PATH="$SDK/usr/lib:${LD_LIBRARY_PATH:-}"
SYSROOT="$SDK/usr/arm-obreey-linux-gnueabi/sysroot"
echo 'int main(){return 0;}' > /tmp/z.cpp
echo "--- g++ ---"
arm-obreey-linux-gnueabi-g++ --version 2>&1 | head -2
arm-obreey-linux-gnueabi-g++ -o /tmp/z /tmp/z.cpp && file /tmp/z
echo "--- clang via libtinfo shim ---"
ls -l "$SDK"/usr/lib/libtinfo* 2>/dev/null | head
