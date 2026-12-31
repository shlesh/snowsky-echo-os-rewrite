#!/bin/sh
# check.sh -- every host test that runs without a player, side by side. Exit 1 when one fails.
#
#   sh tools/check.sh          needs lame flac ffmpeg vorbis-tools opus-tools mtools dosfstools libsdl2-dev
#
# Eight checks of GILB's no longer match its own drawing code (docs/ECHO.md, "Host tests"). They are
# counted: these eight may fail, a ninth may not.
set -u
cd "$(dirname "$0")/.."
out=build/check
rm -rf "$out"
mkdir -p "$out"
CC=${CC:-cc}

job() {  # job NAME ALLOWED_FAILURES COMMAND...: in the background, its output in $out/NAME.log
    n=$1 k=$2
    shift 2
    { "$@" > "$out/$n.log" 2>&1; echo "$? $k" > "$out/$n.exit"; } &
}
drv="firmware/drivers/display.c firmware/drivers/text_stub.c firmware/drivers/panel_init_rknanoc.c \
 firmware/drivers/font.c firmware/drivers/font8x8.c firmware/drivers/panel_io_sim.c"
drivers() {  # drivers NAME [args]: one of firmware/drivers/tests
    t=$1
    shift
    src=$drv
    [ "$t" != test_text ] || src="firmware/drivers/text.c firmware/drivers/icons.c firmware/drivers/fonts/icons_data.c \
 firmware/drivers/fonts/fonts_blob.c firmware/drivers/fonts/fonts_s8.c"
    # shellcheck disable=SC2086
    $CC -std=c99 -Wall -Werror -O1 -Ifirmware/drivers -Ifirmware -o "$out/$t" "firmware/drivers/tests/$t.c" $src &&
        "$out/$t" "$@"
}
layout() {
    for b in 1 2 3; do
        $CC -std=c99 -Wall -Werror -DBOARD=$b -Ifirmware/drivers -Ifirmware -o "$out/layout$b" \
            firmware/drivers/tests/test_emmc_layout.c && "$out/layout$b" || return 1
    done
}
theme() {
    $CC -std=c99 -Wall -Werror -Ifirmware -Ifirmware/theme -o "$out/theme" firmware/theme/tests/test_theme.c \
        firmware/theme/theme.c firmware/theme/themes_builtin.c firmware/theme/theme_file.c \
        firmware/theme/theme_store.c -lm && "$out/theme"
}
small() {  # what the Makefile's host-tests builds one by one
    $CC -std=c99 -Wall -Werror -Ifirmware/ui -Ifirmware -Ifirmware/drivers -o "$out/rects" \
        firmware/ui/tests/test_dirty_rects.c firmware/ui/ui.c && "$out/rects" &&
    $CC -O2 -Wall -Werror -D__udivmoddi4=my_udivmoddi4 -o "$out/udiv" firmware/libc/tests/test_udiv64.c \
        firmware/libc/udiv64.c && "$out/udiv" &&
    $CC -O2 -w -no-pie -Ifirmware -Ifirmware/ui -Ifirmware/drivers -Ifirmware/services -Ifirmware/theme \
        -Ifirmware/coreb -o "$out/eq" firmware/coreb/tests/test_eq_file.c -lm -Wl,--unresolved-symbols=ignore-all &&
    "$out/eq"
}
spectrum() {  # on both screen sizes
    for b in 0 1; do
        $CC -std=c99 -O1 -Wall -Werror -DPANEL_ECHO=$b -Ifirmware -Ifirmware/ui -Ifirmware/drivers -o "$out/spectrum$b" \
            firmware/ui/tests/test_spectrum.c && "$out/spectrum$b" || return 1
    done
}
fonts() {  # the ECHO's: the same letters and lines, and damaged files, with the compiler's checks for memory
    $CC -std=c99 -O1 -g -Wall -Wno-stringop-overflow -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
        -DPANEL_ECHO=1 -Ifirmware/drivers -Ifirmware -o "$out/fonts" firmware/drivers/tests/test_fonts.c \
        firmware/drivers/text.c firmware/drivers/fonts/fonts_blob.c firmware/drivers/fonts/fonts_s8.c &&
        "$out/fonts" 3000 firmware/drivers/fonts/echo/*.fnt
}
powercut() {
    $CC -O2 -Wall -Ifirmware -o "$out/powercut" firmware/services/test_fw_powercut.c firmware/services/fw_update.c \
        firmware/services/scratch.c && "$out/powercut"
}
buttons() {
    make -s sim BOARD=echo && make -s sim BOARD=8g && python3 sim/tests/test_buttons.py && python3 sim/tests/test_games.py
}
games() {  # their rules alone, with the compiler's checks for memory and arithmetic
    $CC -std=gnu11 -O1 -g -Wall -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -Isdk/include -Isdk/games/kit \
        -Isdk/games/adder -Isdk/games/rowfall -Isdk/games/wallop -o "$out/games" sdk/games/tests/rules_test.c \
        sdk/games/*/*_rules.c && "$out/games"
}

job services 0 sh firmware/services/tests/run_tests.sh
job display 0 drivers test_display
job display_list 2 drivers test_display_list
job panel_init 0 drivers test_panel_init
job font 4 drivers test_font_ppm "$out/font.ppm"
job text 1 drivers test_text firmware/drivers/tests/golden firmware/drivers/fonts/deva_hb.txt "$out"
job storage_layout 0 layout
job rescue_read 0 python3 -B tools/rescue_read.py --test
job rescue_write 0 python3 -B tools/rescue_write.py --test
job theme 0 theme
job looks 0 python3 -B tools/theme_check.py --test
job small 0 small
job spectrum 0 spectrum
job fonts 0 fonts
job powercut 0 powercut
job fs_write 1 python3 tools/test_fs_write.py
job games 0 games
job buttons 0 buttons
wait

bad=0
for e in "$out"/*.exit; do
    n=$(basename "$e" .exit)
    read -r code allowed < "$e"
    fails=$(grep -c 'FAIL\|text missing' "$out/$n.log")
    if [ "$code" -eq 0 ]; then
        echo "ok      $n"
    elif [ "$allowed" -gt 0 ] && [ "$fails" -gt 0 ] && [ "$fails" -le "$allowed" ]; then
        echo "ok      $n ($fails known)"
    else
        echo "FAILED  $n"
        tail -25 "$out/$n.log" | sed 's/^/        /'
        bad=1
    fi
done
exit $bad
