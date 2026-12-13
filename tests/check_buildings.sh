#!/usr/bin/env bash
# SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
adf=${1:?usage: check_buildings.sh ORIGINAL.adf [fa18]}
bin=${2:-"$repo/build/fa18"}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy

run() {
  local name=$1
  shift
  "$bin" --renderer new --fast --det-timing --frames 4002 --script "$repo/tests/scenarios/free1.txt" \
    --ram-hash 50 --screenshot 4000 "$tmp/$name.ppm" "$@" "$adf" >"$tmp/$name.log" 2>&1 ||
    { tail "$tmp/$name.log"; exit 1; }
  grep '^\[ramhash\]' "$tmp/$name.log" >"$tmp/$name.hash"
  grep -q 'frame 4000 ' "$tmp/$name.hash"
  cmp "$tmp/base.hash" "$tmp/$name.hash"
}

# The control tower shaft is about 1 km forward of the starting view.
echo '1070595 1093780 500 60 220 28 9 9 9' >"$tmp/near"
echo '1071030 1096978 1000 60 440 28 9 9 9' >"$tmp/far"
run base
run near --buildings "$tmp/near"
run far --buildings "$tmp/far"
sample="$repo/examples/airfield.buildings"
tac "$sample" >"$tmp/reversed"
run sample --buildings "$sample"
run reversed --buildings "$tmp/reversed"
cmp "$tmp/sample.ppm" "$tmp/reversed.ppm"
if cmp -s "$tmp/base.ppm" "$tmp/sample.ppm"; then
  echo "No buildings visible" >&2
  exit 1
fi
# Type 73 is 160 x 800 x 160 model units at shift 1.
echo 'model 73 1069150 1091720 28' >"$tmp/model"
echo '1069150 1091720 30.48 30.48 152.4 28 10 13 8' >"$tmp/box"
run model --buildings "$tmp/model"
run box --buildings "$tmp/box"
skyline="$repo/examples/skyline.buildings"
tac "$skyline" >"$tmp/backwards"
run skyline --buildings "$skyline"
run backwards --buildings "$tmp/backwards"
cmp "$tmp/skyline.ppm" "$tmp/backwards.ppm"
export FA18_VR_SIM=0,0,0,90,480,64
run stereo --vr
run added --vr --buildings "$sample"
run models --vr --buildings "$skyline"

python3 - "$tmp" <<'PY'
from pathlib import Path
import sys

def pixels(name):
    with (Path(sys.argv[1]) / (name + '.ppm')).open('rb') as f:
        assert f.readline().strip() == b'P6'
        w, h = map(int, f.readline().split())
        assert f.readline().strip() == b'255'
        data = f.read()
        assert len(data) == 3*w*h
        def pixel(x):
            i = 3 * (int(h*.38)*w + int(w*x))
            return data[i:i+3]
        return pixel(.147), pixel(.10)  # shaft and adjacent sky

tower, sky = pixels('base')
wall, beside = pixels('near')
assert tower != sky and wall == beside and wall not in (tower, sky)
assert pixels('far') == (tower, wall)
# A slice between the tower shaft and roof crosses four thin supports.
# The far wall shows through the gaps. The near wall hides every support.
def cab(name):
    with (Path(sys.argv[1]) / (name + '.ppm')).open('rb') as f:
        assert f.readline().strip() == b'P6'
        w, h = map(int, f.readline().split())
        assert f.readline().strip() == b'255'
        data = f.read()
        row = int(.293 * h) * w
        return [data[3*i:3*i+3] for i in range(row + int(.125*w), row + int(.17*w))]

assert all(p == wall for p in cab('near'))
far_cab = cab('far')
assert sum(p != wall for p in far_cab) >= 4
assert far_cab[len(far_cab) // 2] == wall

def eyes(name):
    with (Path(sys.argv[1]) / (name + '.ppm')).open('rb') as f:
        assert f.readline().strip() == b'P6'
        w, h = map(int, f.readline().split())
        assert f.readline().strip() == b'255'
        data = f.read()
        return [b''.join(data[y*w*3+x:y*w*3+x+w*3//2] for y in range(h))
                for x in (0, w*3//2)]

# The model includes a ground shadow. Compare above the horizon.
def above(name):
    with (Path(sys.argv[1]) / (name + '.ppm')).open('rb') as f:
        assert f.readline().strip() == b'P6'
        w, h = map(int, f.readline().split())
        assert f.readline().strip() == b'255'
        return f.read(w * 3 * int(h * .44))

reference = above('box')
assert reference != above('base')
assert sum(a != b for a, b in zip(reference, above('model'))) < 60
for name in ('added', 'models'):
    for before, after in zip(eyes('stereo'), eyes(name)):
        assert before != after
print('PASS')
PY
