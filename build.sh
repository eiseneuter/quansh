#!/usr/bin/env bash
# Baut Quansh und legt fertige Pakete unter dist/ ab.
#   ./build.sh linux     -> schneller nativer Linux-Build zum Entwickeln (build/linux/dist/Quansh)
#   ./build.sh appimage  -> Linux-AppImage im Ubuntu-20.04-Docker-Container (abwaertskompatibel)
#   ./build.sh windows   -> Windows-64-Bit-EXE per llvm-mingw, verpackt als ZIP
#   ./build.sh all       -> appimage + windows
#   ./build.sh test      -> nativer Build + Selbsttest, Fuzz und Tutorial-Durchlauf ohne Fenster
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
mkdir -p dist

build_linux() {
  cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release
  cmake --build build/linux
  echo "-> build/linux/dist/Quansh"
}

build_windows() {
  local tc="${LLVM_MINGW_ROOT:-$PWD/toolchains/llvm-mingw}"
  if [ ! -x "$tc/bin/x86_64-w64-mingw32-clang" ] && ! command -v x86_64-w64-mingw32-clang >/dev/null; then
    echo "llvm-mingw fehlt. Ein Release von https://github.com/mstorsjo/llvm-mingw/releases" >&2
    echo "(llvm-mingw-...-ucrt-ubuntu-...-x86_64.tar.xz) nach toolchains/llvm-mingw/ entpacken" >&2
    echo "oder LLVM_MINGW_ROOT=/pfad/zu/llvm-mingw setzen." >&2
    exit 1
  fi
  cmake -S . -B build/windows -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake -DLLVM_MINGW_ROOT="$tc"
  cmake --build build/windows
  local stage=dist/Quansh-windows-x86_64
  rm -rf "$stage" && mkdir -p "$stage"
  cp -a build/windows/dist/Quansh.exe build/windows/dist/assets "$stage/"
  if [ -x "$tc/bin/x86_64-w64-mingw32-strip" ]; then "$tc/bin/x86_64-w64-mingw32-strip" "$stage/Quansh.exe"; fi
  rm -f dist/Quansh-windows-x86_64.zip
  if command -v zip >/dev/null; then
    (cd dist && zip -qr Quansh-windows-x86_64.zip Quansh-windows-x86_64)
  else
    python3 -c "import shutil; shutil.make_archive('dist/Quansh-windows-x86_64', 'zip', 'dist', 'Quansh-windows-x86_64')"
  fi
  echo "-> dist/Quansh-windows-x86_64.zip"
}

run_tests() {
  build_linux
  export SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy
  local q=build/linux/dist/Quansh
  "$q" --selftest 10 --seed 1
  "$q" --fuzz 2000 --seed 1
  "$q" --script "$(cat tests/tutorial.script)" | tail -1
}

case "${1:-linux}" in
  linux) build_linux ;;
  appimage) packaging/linux/build_appimage.sh ;;
  windows) build_windows ;;
  all) packaging/linux/build_appimage.sh; build_windows ;;
  test) run_tests ;;
  *) echo "Aufruf: $0 [linux|appimage|windows|all|test]" >&2; exit 1 ;;
esac
