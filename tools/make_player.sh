#!/bin/sh
# make_player.sh VERSION OUT_DIR -- the player's files of a release, from the build/ECHO_OS.IMG that was tested
# (.github/workflows/release.yml): ECHO_OS.IMG and snowsky-echo-os-VERSION-player.zip with the install tools.
set -eu
[ $# -eq 2 ] || { sed -n '2,3p' "$0"; exit 2; }
root=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$2"
out=$(cd "$2" && pwd)
cd "$root"
n=snowsky-echo-os-$1-player
p=build/release-player/$n
rm -rf build/release-player
mkdir -p "$p"
cp build/ECHO_OS.IMG tools/rescue_read.py tools/rescue_write.py LICENSE THIRD_PARTY.md release/OFL.txt "$p/"
cp docs/INSTALL.md "$p/INSTALL.txt"
printf '\nVersion %s. Source and licence (GPL-3.0): https://github.com/shlesh/snowsky-echo-os-rewrite/tree/v%s\n' "$1" "$1" >> "$p/INSTALL.txt"
sed -i 's/$/\r/' "$p/INSTALL.txt"
cp build/ECHO_OS.IMG "$out/"
rm -f "$out/$n.zip"
(cd build/release-player && zip -qr "$out/$n.zip" "$n")
