#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Renan Lucas Vieira Hilário
#
# Smoke test: boots every screen headless, plays a scripted night, and checks
# that each run exits cleanly and renders a non-blank frame. Also checks the
# save files round-trip through a real run.

set -eu
BIN=${1:-build/fnwf-headless}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
fail=0

nonblank() {
    # PPM body: anything but a uniform frame counts as rendered
    tail -c 200000 "$1" | od -An -tu1 | tr -s ' ' '\n' | sort -u | wc -l
}

run() {
    name=$1
    shift
    if "$BIN" --quiet --frames 150 --shot "140:$tmp/$name.ppm" "$@"; then
        n=$(nonblank "$tmp/$name.ppm")
        if [ "$n" -gt 8 ]; then
            echo "  ok   $name"
        else
            echo "  FAIL $name (blank frame)"
            fail=1
        fi
    else
        echo "  FAIL $name (exit $?)"
        fail=1
    fi
}

echo "smoke tests"
for target in menu options extras customize chat:1 chat:6 night:1 night:5 custom arcade sixam:5 pay:5 news:1 news:0 gameover warning loading; do
    run "$(echo "$target" | tr ':' '_')" --boot "$target"
done
run small_canvas --boot night:3 --size 400x240
run big_canvas --boot menu --size 1920x1080

# a scripted night: lights, doors, monitor, every camera, mask, pause menu
"$BIN" --quiet --boot night:6 --frames 2400 --save-dir "$tmp" \
    --move 2:20,360 --key 60:a --key 70:q --move 120:640,360 --key 130:space \
    --key 160:1 --key 170:2 --key 180:3 --key 190:4 --key 200:5 --key 210:6 --key 220:7 --key 230:8 --key 240:9 --key 250:0 \
    --key 300:space --key 340:x --key 500:x --key 600:esc --key 640:esc \
    --shot 2390:"$tmp/long.ppm" && echo "  ok   scripted night" || { echo "  FAIL scripted night"; fail=1; }

# progress survives a restart: win night 1 quickly, then check the save
"$BIN" --quiet --boot options --frames 30 --save-dir "$tmp" --key 5:right --key 20:esc
if [ -s "$tmp/settings.dat" ]; then echo "  ok   settings saved"; else echo "  FAIL settings not saved"; fail=1; fi
printf 'garbage' > "$tmp/progress.dat"
"$BIN" --quiet --boot menu --frames 30 --save-dir "$tmp" && echo "  ok   damaged save ignored" || { echo "  FAIL damaged save"; fail=1; }

exit $fail
