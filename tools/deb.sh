#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The CardputerZero's build (build/cp0) as a Debian package for its apt: dist/zerowave_<version>_arm64.deb.
#   /usr/lib/zerowave/                    the program, mods/ (the synths) and cards/
#   /usr/bin/zerowave                     a link to it
#   /usr/share/APPLaunch/applications/    the launcher's entry, and its icon in /usr/share/APPLaunch/share/images
# Run by `make deb` inside debian:trixie (arm64); by hand: tools/deb.sh 0.1.0 (needs dpkg-deb).
set -e
VER="$1"
[ -n "$VER" ] || { echo "usage: tools/deb.sh VERSION" >&2; exit 2; }
[ -x build/cp0/zerowave ] || { echo "build/cp0/zerowave: make cp0 first" >&2; exit 1; }
PKG="$(mktemp -d)/zerowave"
mkdir -p "$PKG/DEBIAN" "$PKG/usr/lib/zerowave" "$PKG/usr/bin" "$PKG/usr/share/APPLaunch/applications" \
         "$PKG/usr/share/APPLaunch/share/images" "$PKG/usr/share/doc/zerowave"
# the program and the synths that have their own repository (instruments/), not those built from local/
mkdir -p "$PKG/usr/lib/zerowave/mods" "$PKG/usr/lib/zerowave/cards"
cp build/cp0/zerowave "$PKG/usr/lib/zerowave/"
for d in instruments/*/; do
  ID="$(basename "$d")"
  cp "build/cp0/mods/$ID.so" "$PKG/usr/lib/zerowave/mods/"
  cp "build/cp0/cards/$ID.card" "build/cp0/cards/$ID.thumb" "$PKG/usr/lib/zerowave/cards/"
done
ln -s ../lib/zerowave/zerowave "$PKG/usr/bin/zerowave"
cp assets/zerowave.png "$PKG/usr/share/APPLaunch/share/images/zerowave_100.png"
cp README.md LICENSE "$PKG/usr/share/doc/zerowave/"
cat > "$PKG/usr/share/APPLaunch/applications/zerowave.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Zerowave
Comment=FM-1 synths, in your pocket
Exec=/usr/bin/zerowave
Icon=share/images/zerowave_100.png
Terminal=false
Categories=AudioVideo;Audio;
StartupNotify=false
EOF
cat > "$PKG/DEBIAN/control" <<EOF
Package: zerowave
Version: $VER
Architecture: arm64
Maintainer: Santein <https://github.com/Santein>
Depends: libasound2t64 | libasound2
Section: sound
Priority: optional
Homepage: https://github.com/Santein/zerowave
Description: fm1-dock's synths as native programs for the M5Stack CardputerZero
 The synths written for the M-VAVE FM-1's fm1-dock, built for the CardputerZero's
 Linux and played from its keyboard, with a face of their own on its 320 x 170 screen.
EOF
mkdir -p dist
dpkg-deb --root-owner-group --build "$PKG" "dist/zerowave_${VER}_arm64.deb"
rm -rf "$(dirname "$PKG")"
