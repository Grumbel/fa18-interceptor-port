#!/usr/bin/env bash
# SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
adf=${1:?usage: check_mapped_scenery.sh ORIGINAL.adf [fa18]}
bin=${2:-"$repo/build/fa18"}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy

# Move the building behind the pilot to the right of the 4:3 picture.
"$bin" --world-dump "$tmp/world" "$adf"
sed 's/obj 74 1072128 1090560/obj 74 1068510 1091193/' "$tmp/world" >"$tmp/side.world"
echo 'model 74 1068510 1091193 0' >"$tmp/side.buildings"
run() {
  local name=$1
  shift
  awk '$1 < 4000' "$repo/tests/scenarios/free1.txt" >"$tmp/script"
  for i in {4000..4007}; do echo "$i shot $tmp/$name$i.ppm" >>"$tmp/script"; done
  "$bin" --renderer new --fast --det-timing --frames 4009 --script "$tmp/script" \
    --ram-hash 50 "$@" "$adf" >"$tmp/$name.log" 2>&1 || { tail "$tmp/$name.log"; exit 1; }
  grep '^\[ramhash\]' "$tmp/$name.log" >"$tmp/$name.hash"
  grep -q 'frame 4000 ' "$tmp/$name.hash"
}

run clear --world "$tmp/side.world"
run haze --world "$tmp/side.world" --haze
run placed --buildings "$tmp/side.buildings" --haze
cmp "$tmp/clear.hash" "$tmp/haze.hash"
for i in {4000..4007}; do cmp "$tmp/haze$i.ppm" "$tmp/placed$i.ppm"; done

# The default map has a type 74 behind the starting view. Turning only
# the head cannot put its cell into the game's forward section script.
export FA18_VR_SIM=-120,0,0,90,480,64
run original --vr --original-buildings
run turned --vr
run mist --vr --haze
cmp "$tmp/original.hash" "$tmp/turned.hash"
cmp "$tmp/turned.hash" "$tmp/mist.hash"

python3 - "$tmp" <<'PY'
from pathlib import Path
import sys

def image(name, frame):
    with (Path(sys.argv[1]) / f'{name}{frame}.ppm').open('rb') as f:
        assert f.readline().strip() == b'P6'
        w, h = map(int, f.readline().split())
        assert f.readline().strip() == b'255'
        data = f.read()
        assert len(data) == w*h*3
    def pixel(x, y):
        i = 3*(int(y*h)*w + int(x*w))
        return data[i:i+3]
    return pixel

for i in range(4000, 4008):
    clear, haze, original, turned, mist = (image(n, i) for n in
        ('clear', 'haze', 'original', 'turned', 'mist'))
    # Same grey pen. The more distant tower should pick up more blue.
    assert clear(.94,.41) == clear(.147,.38) != clear(.1,.1)
    assert clear(.94,.41)[2] < haze(.94,.41)[2] < haze(.147,.38)[2]
    for x,y in [(.5,.2), (.5,.54), (.5,.9)]:
        assert clear(x,y) == haze(x,y)
    for x in (.255, .755):
        assert original(x,.48) == original(x,.3)
        assert turned(x,.48) != original(x,.48)
        assert mist(x,.48) != turned(x,.48)
        assert mist(x,.3) == original(x,.3)
print('PASS')
PY
