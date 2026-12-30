#!/bin/sh
# mkdemo.sh OUT.img -- a small disk image with six short made-up songs, for trying the simulator without
# music of your own. Needs ffmpeg and what mkimage.sh needs.
set -eu
[ $# -eq 1 ] || { echo "usage: $0 OUT.img" >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
song() {  # folder, number, title, artist, seconds, three notes in Hz
    mkdir -p "$d/$1"
    ffmpeg -nostdin -v error -f lavfi -i \
        "aevalsrc='0.12*(sin(2*PI*$6*t)+sin(2*PI*$7*t)+sin(2*PI*$8*t))*(0.6+0.4*sin(2*PI*t/2))':s=44100:d=$5" \
        -af "aformat=channel_layouts=stereo,afade=in:d=1,afade=out:st=$(($5 - 2)):d=2" -sample_fmt s16 \
        -metadata title="$3" -metadata artist="$4" -metadata album="$1" -metadata track="$2" \
        -metadata date=2026 -metadata genre=Demo "$d/$1/0$2 $3.flac"
}
song "Night Drive" 1 "Neon Rain" "Test Signal" 40 220 262 330 &
song "Night Drive" 2 "Glass Harbour" "Test Signal" 35 196 247 294 &
song "Night Drive" 3 "Low Orbit" "Test Signal" 50 110 165 220 &
song "Small Rooms" 1 "Paper Lanterns" "Demo Quartet" 30 262 330 392 &
song "Small Rooms" 2 "Second Window" "Demo Quartet" 45 175 220 262 &
song "Small Rooms" 3 "A Long Title That Does Not Fit On One Line Of The Screen" "Demo Quartet" 30 147 220 294 &
wait
[ "$(find "$d" -name '*.flac' | wc -l)" -eq 6 ] || { echo "a song could not be made" >&2; exit 1; }
printf '[00:02.00]Six made-up songs\n[00:08.00]to try the player with\n[00:14.00]Change the buttons\n[00:20.00]in Settings, Buttons\n[00:28.00]and pick a theme\n' \
    > "$d/Night Drive/01 Neon Rain.lrc"
sh "$here/mkimage.sh" "$d" "$1"
