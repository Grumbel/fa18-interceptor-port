#!/usr/bin/env bash
# SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
# Use a private display so injected keys cannot reach another application.
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
adf=${1:?usage: check_free_camera.sh ORIGINAL.adf [fa18]}
bin=${2:-"$repo/build/fa18"}
if [[ ${3:-} != --inside-xvfb ]]; then
  exec timeout 120 xvfb-run -a bash "$0" "$adf" "$bin" --inside-xvfb
fi
tmp=$(mktemp -d)
pid=
cleanup() {
  if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || true; fi
  rm -rf "$tmp"
}
trap cleanup EXIT
export SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=dummy FA18_SCENE_AUDIT=1
awk '$1 < 4000' "$repo/tests/scenarios/free1.txt" >"$tmp/script"
echo '4000 fast off' >>"$tmp/script"
args=(--renderer new --fast --det-timing --frames 4230 --script "$tmp/script" --ram-hash 50 "$adf")
"$bin" "${args[@]}" >"$tmp/control" 2>&1
"$bin" "${args[@]}" >"$tmp/camera" 2>&1 &
pid=$!
until grep -q '^scene-audit' "$tmp/camera"; do kill -0 "$pid"; sleep .1; done
win=$(xdotool search --name 'F/A-18 Interceptor' | tail -1)
title() { xdotool getwindowname "$win"; }
await_title() {
  for i in {1..100}; do
    if [[ $(title) == "$1"* ]]; then return; fi
    sleep .05
  done
  title >&2
  exit 1
}
xdotool windowfocus "$win" key End
await_title 'Free camera [full]'
start=$(title)
xdotool keydown shift keydown e keydown w keydown Right
sleep .5
xdotool keyup Right keyup w keyup e keyup shift key Tab
await_title 'Free camera [independent]'
moved=$(title)
[[ ${start#*]} != "${moved#*]}" ]]
xdotool key r
await_title "Free camera [independent]${start#*]}"
xdotool key Escape
await_title 'F/A-18 Interceptor'
wait "$pid"
pid=
grep -q 'water_triangles=1393 captured=0 replaced=0 retained=0 unscaled=0 moving=2 ' "$tmp/camera"
grep -q '^\[ramhash\] frame 4200 ' "$tmp/camera"
diff <(grep '^\[ramhash\]' "$tmp/control") <(grep '^\[ramhash\]' "$tmp/camera")
echo PASS
