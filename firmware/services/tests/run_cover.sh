#!/bin/sh
# Album covers host test: make the pictures and songs, build under ASan/UBSan, run.
# Usage: firmware/services/tests/run_cover.sh [damaged copies of each file]   Needs python3, ffmpeg.
set -e
cd "$(dirname "$0")"

mkdir -p .work
python3 gen_cover_fixtures.py .work/covers
${CC:-cc} -Wall -Wextra -Werror -std=c99 -g -O2 -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I.. -o .work/test_cover test_cover.c ../jpeg.c ../cover_find.c
.work/test_cover .work/covers "${1:-40}"
