# Build-Umgebung fuer die abwaertskompatible Linux-Version von Quansh.
# Ubuntu 20.04 = glibc 2.31: das Ergebnis laeuft auf Ubuntu 20.04+, Debian 11+, Fedora 32+,
# openSUSE Leap 15.3+, SteamOS 3 usw. Ein auf dem Entwicklungsrechner gebautes Binary verlangt
# dessen (meist viel neuere) glibc und startet auf aelteren Distributionen nicht.
FROM ubuntu:20.04
ENV DEBIAN_FRONTEND=noninteractive TZ=Etc/UTC
RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential cmake ninja-build pkg-config ca-certificates curl file desktop-file-utils \
      meson libcairo2-dev libpango1.0-dev \
      libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev libxtst-dev \
      libxinerama-dev libwayland-dev libxkbcommon-dev wayland-protocols \
      libegl1-mesa-dev libgl1-mesa-dev libgles2-mesa-dev libdrm-dev libgbm-dev libvulkan-dev \
      libasound2-dev libpulse-dev libdbus-1-dev libudev-dev libibus-1.0-dev \
    && rm -rf /var/lib/apt/lists/*

# libdecor gibt es in 20.04 noch nicht. SDL braucht zum Bauen nur Header + pkg-config und laedt die
# Bibliothek zur Laufzeit per dlopen vom Zielsystem (Fensterrahmen unter GNOME/Wayland).
RUN curl -fsSL https://gitlab.freedesktop.org/libdecor/libdecor/-/archive/0.2.2/libdecor-0.2.2.tar.gz \
      | tar -xz -C /tmp \
    && cd /tmp/libdecor-0.2.2 \
    && meson setup build --prefix=/usr --buildtype=release -Ddemo=false -Dgtk=disabled -Ddbus=disabled \
    && ninja -C build install \
    && rm -rf /tmp/libdecor-0.2.2

ENV APPIMAGE_EXTRACT_AND_RUN=1 HOME=/tmp
WORKDIR /src
