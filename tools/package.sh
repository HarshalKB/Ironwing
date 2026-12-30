#!/bin/bash
# Makes copies of the game to give to other people, in dist/.   tools/package.sh [windows] [linux]
set -e
cd "$(dirname "$0")/.."
[ $# -gt 0 ] || set -- windows linux
mkdir -p dist
for what; do
  T=$(mktemp -d); D=$T/IRONWING; mkdir "$D"; cp -r assets docs licenses README.md LICENSE THIRD-PARTY.md "$D/"
  case $what in
    windows)
      make -j6 windows
      cp build-win/IRONWING.exe third_party/windows/SDL2.dll third_party/windows/README-SDL.txt src/win/README-WINDOWS.txt "$D/"
      rm -f dist/IRONWING-windows.zip; (cd "$T" && zip -qr "$OLDPWD/dist/IRONWING-windows.zip" IRONWING) ;;
    linux)   # for any 64-bit processor from about 2010 on; the normal build only suits this computer's
      make -j6 portable
      cp build-portable/flightsim "$D/"; mkdir "$D/lib"
      cp -L /usr/lib/x86_64-linux-gnu/libSDL2-2.0.so.0 /usr/lib/x86_64-linux-gnu/libGLEW.so.2.2 "$D/lib/"
      printf '#!/bin/bash\ncd "$(dirname "$0")"\nLD_LIBRARY_PATH="$PWD/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" exec ./flightsim "$@"\n' > "$D/run.sh"; chmod +x "$D/run.sh"
      tar -C "$T" -czf dist/IRONWING-linux.tar.gz IRONWING ;;
    *) echo "unknown: $what"; exit 1 ;;
  esac
  rm -rf "$T"
done
ls -lh dist
