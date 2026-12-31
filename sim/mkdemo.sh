#!/bin/sh
# mkdemo.sh OUT.img -- a small disk image with six short made-up songs and two covers, for trying the simulator without
# music of your own. Needs ffmpeg and what mkimage.sh needs.
set -eu
[ $# -eq 1 ] || { echo "usage: $0 OUT.img" >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cover() {  # name, then red, green and blue of each pixel; X and Y go from 0 to 599
    ffmpeg -nostdin -v error -f lavfi -i color=black:s=600x600 -vf "format=gbrp,geq=r='$2':g='$3':b='$4'" \
        -frames:v 1 -q:v 3 "$d/$1.jpg"
}
sun='lt(hypot(X-300,Y-270),190)*lt(Y,420)*gte(mod(Y,34)+40*lt(Y,250),(Y-250)/7)'
road='gte(Y,420)*lt(min(mod(Y*Y/900,14),abs(mod((X-300)*90/(Y-390)+600,30))/2),1.2)'
sky="lt(Y,420)*(1-$sun)"
room='floor(max(abs(X-300),abs(Y-300)*1.1)/38)'
cover "Night Drive" "255*$sun+(20+Y/3)*$sky+230*$road" "(230-Y/2.4)*$sun+(8+Y/20)*$sky+30*$road" "(40+Y/4)*$sun+(50+Y/5)*$sky+(30+170*$road)*gte(Y,420)" &
cover "Small Rooms" "250-$room*24" "205-$room*22+8*lt(X,300)" "120-$room*6+$room*$room*2" &
wait
song() {  # folder, number, title, artist, seconds, three notes in Hz
    mkdir -p "$d/$1"
    ffmpeg -nostdin -v error -i "$d/$1.jpg" -f lavfi -i \
        "aevalsrc='0.12*(sin(2*PI*$6*t)+sin(2*PI*$7*t)+sin(2*PI*$8*t))*(0.6+0.4*sin(2*PI*t/2))':s=44100:d=$5" \
        -map 1:a -map 0:v -c:v copy -disposition:v attached_pic -af "aformat=channel_layouts=stereo,afade=in:d=1,afade=out:st=$(($5 - 2)):d=2" -sample_fmt s16 \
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
rm "$d"/*.jpg
[ "$(find "$d" -name '*.flac' | wc -l)" -eq 6 ] || { echo "a song could not be made" >&2; exit 1; }
printf '[00:02.00]Six made-up songs\n[00:08.00]to try the player with\n[00:14.00]Change the buttons\n[00:20.00]in Settings, Buttons\n[00:28.00]and pick a theme\n' \
    > "$d/Night Drive/01 Neon Rain.lrc"
sh "$here/mkimage.sh" "$d" "$1"
