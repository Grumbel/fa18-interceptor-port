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

run captured --original-scenery
run fogged --original-scenery --haze
cmp "$tmp/captured.hash" "$tmp/fogged.hash"
run clear --world "$tmp/side.world"
run haze --world "$tmp/side.world" --haze
run placed --buildings "$tmp/side.buildings" --haze
cmp "$tmp/clear.hash" "$tmp/haze.hash"
for i in {4000..4007}; do cmp "$tmp/haze$i.ppm" "$tmp/placed$i.ppm"; done

# Move each model into view via a world edit and compare with its
# independently placed counterpart. The original slot is behind us.
for type in 32 70; do
  sed "s/obj 74 1072128 1090560/obj $type 1069500 1093583/" "$tmp/world" >"$tmp/model.world"
  echo "model $type 1069500 1093583 0" >"$tmp/model.buildings"
  run "map$type" --world "$tmp/model.world"
  run "extra$type" --buildings "$tmp/model.buildings"
  cmp "$tmp/map${type}4000.ppm" "$tmp/extra${type}4000.ppm"
  cmp "$tmp/placed.hash" "$tmp/extra$type.hash"
done

# Raise the eye to about 5,000 ft. A finite ground quad leaves a strip
# of clear land at the horizon, most apparent from this height.
awk '$1 < 4000' "$repo/tests/scenarios/free1.txt" >"$tmp/script"
echo "4000 poke 5b494 00100000 l" >>"$tmp/script"
echo "4020 shot $tmp/high4020.ppm" >>"$tmp/script"
"$bin" --renderer new --fast --det-timing --frames 4021 --script "$tmp/script" \
  --haze "$adf" >"$tmp/high.log" 2>&1 || { tail "$tmp/high.log"; exit 1; }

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

# At 5,000 ft the horizon crosses y=.42. Even at grazing incidence,
# grass keeps its green and picks up a limited blue tint right to the edge.
high = image('high', 4020)
for y in range(305, 325):
    r, g, b = high(.12, y/720)
    assert 50 < b < 70 and g > b > r, (y, r, g, b)
# Distant sea across the shoreline still has distinct blue water.
assert 120 < high(.12, 340/720)[2] < 135
assert 25 < high(.12, .75)[2] < 50
# Adjacent dither samples on a smooth patch should differ by one step.
stripe = [high(x/1280, 532/720)[2] for x in range(110, 118)]
assert max(stripe) - min(stripe) == 1

# Check the bridge cables and the hill face against the sky, so that
# two missing models cannot satisfy the placement comparisons.
for name, pen in [('map32', bytes((136,0,0))), ('map70', bytes((0,51,0)))]:
    sample = image(name, 4000)
    assert any(sample(x/640, y/360) == pen
               for y in range(50, 158) for x in range(120, 400)), name

for i in range(4000, 4008):
    clear, haze, original, turned, mist = (image(n, i) for n in
        ('clear', 'haze', 'original', 'turned', 'mist'))
    # Neutral grey gets slightly bluer with distance, without darkening.
    assert clear(.94,.41) == clear(.147,.38) != clear(.1,.1)
    near, far = haze(.94,.41), haze(.147,.38)
    assert clear(.94,.41)[2] <= near[2] < far[2] <= clear(.147,.38)[2] + 6
    assert far[2] > far[0] >= clear(.147,.38)[0] - 1
    # Threshold paint is brighter than adjoining pavement.
    assert clear(.42,.52)[0] > clear(.5,.54)[0]
    # Ground contrast falls with distance on both sides of the pavement.
    assert abs(clear(.12,.54)[2] - haze(.12,.54)[2]) <= 1
    assert haze(.12,.54)[2] < haze(.12,.46)[2]
    # The original tower extends above the horizon, outside the ground pass.
    captured, fogged = image('captured', i), image('fogged', i)
    assert captured(.147,.38)[2] < fogged(.147,.38)[2] <= captured(.147,.38)[2] + 6
    assert abs(clear(.5,.54)[2] - haze(.5,.54)[2]) <= 1
    assert clear(.5,.2)[2] < haze(.5,.1)[2] < haze(.5,.2)[2] < haze(.5,.3)[2]
    assert clear(.5,.9) == haze(.5,.9)
    for x in (.255, .755):
        assert original(x,.48) == original(x,.3)
        assert turned(x,.48) != original(x,.48)
        assert mist(x,.48) != turned(x,.48)
        assert mist(x,.3)[2] > original(x,.3)[2]
print('PASS')
PY
