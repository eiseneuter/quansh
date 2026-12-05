#!/usr/bin/env bash
# Laeuft IM Container (siehe build_appimage.sh): baut Quansh gegen die alte glibc von Ubuntu 20.04
# und verpackt es als AppImage.
set -euo pipefail
cd /src
ARCH=x86_64
CACHE=packaging/linux/cache
mkdir -p "$CACHE" dist

cmake -S . -B build/linux-compat -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/linux-compat

APPDIR=build/appimage/Quansh.AppDir
rm -rf build/appimage
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/share/quansh" "$APPDIR/usr/share/applications" \
         "$APPDIR/usr/share/icons/hicolor/256x256/apps"
cp build/linux-compat/dist/Quansh "$APPDIR/usr/bin/Quansh"
strip "$APPDIR/usr/bin/Quansh"
cp -a assets "$APPDIR/usr/share/quansh/assets"   # vom Spiel unter ../share/quansh/assets gefunden
cp packaging/linux/quansh.desktop "$APPDIR/quansh.desktop"
cp packaging/linux/quansh.desktop "$APPDIR/usr/share/applications/quansh.desktop"
cp assets/icon.png "$APPDIR/quansh.png"
cp assets/icon.png "$APPDIR/usr/share/icons/hicolor/256x256/apps/quansh.png"
ln -s quansh.png "$APPDIR/.DirIcon"
cat > "$APPDIR/AppRun" <<'APPRUN'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
exec "$HERE/usr/bin/Quansh" "$@"
APPRUN
chmod +x "$APPDIR/AppRun"

# Werkzeuge werden einmal geladen und in packaging/linux/cache/ aufbewahrt.
TOOL="$CACHE/appimagetool"
RUNTIME="$CACHE/runtime-$ARCH"
if [ ! -x "$TOOL" ]; then
  curl -fL -o "$TOOL" "https://github.com/AppImage/AppImageKit/releases/download/continuous/appimagetool-$ARCH.AppImage"
  chmod +x "$TOOL"
fi
# Statisch gelinkte AppImage-Runtime: das Zielsystem braucht weder libfuse2 noch libfuse3.
if [ ! -f "$RUNTIME" ]; then
  curl -fL -o "$RUNTIME" "https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-$ARCH" \
    || curl -fL -o "$RUNTIME" "https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-$ARCH"
fi
if ! head -c 4 "$RUNTIME" | grep -q $'\x7fELF'; then
  echo "$RUNTIME ist keine gueltige ELF-Datei." >&2
  exit 1
fi

# Erst unter anderem Namen schreiben: ein noch laufendes altes AppImage laesst sich nicht ueberschreiben.
OUT=dist/Quansh-$ARCH.AppImage
ARCH=$ARCH APPIMAGE_EXTRACT_AND_RUN=1 "$TOOL" --runtime-file "$RUNTIME" "$APPDIR" "$OUT.neu"
chmod +x "$OUT.neu"
mv -f "$OUT.neu" "$OUT"
echo "glibc-Anforderung des Programms:"
objdump -T "$APPDIR/usr/bin/Quansh" | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1
