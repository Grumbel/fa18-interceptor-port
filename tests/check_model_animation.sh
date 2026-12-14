#!/usr/bin/env bash
# SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
adf=${1:?usage: check_model_animation.sh ORIGINAL.adf [build-directory]}
build=${2:-"$repo/build"}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
"$build/fa18" --terrain-dump "$tmp/water" "$adf"
"$build/fa18" --scenery-dump "$tmp/map" "$adf"
cat "$repo/tests/data/cockpit_dynamic.txt" - >"$tmp/takeoff" <<'SCRIPT'
3900 joy d
4050 joy -
4100 key 24
4160 key 59
4240 key 24
4350 key 58
4500 quit
SCRIPT
"$build/fa18" --fast --flight-log "$tmp/log" --script "$tmp/takeoff" --frames 4510 "$adf"

# Fix camera and pose, then change just the state of one instance.
cat >"$tmp/poses" <<'POSES'
fa18-flight 4
1 0 100000 0 0 0 0 17 -1 0 1 1 -5 0 101280 30000 0 0 0 0 0 0
2 0 100000 0 0 0 0 17 -1 0 1 1 -5 0 101280 30000 0 0 0 0 0 48
3 0 100000 0 0 0 0 17 -1 0 1 1 -5 0 101280 30000 0 0 0 0 0 96
4 0 100000 0 0 0 0 17 -1 0 1 1 -5 0 101280 30000 0 0 0 0 0 224
5 0 100000 0 0 0 0 17 -1 0 1 1 -9 38912 34720 100000 0 0 0 0 0 0
6 0 100000 0 0 0 0 17 -1 0 1 1 -9 38912 34720 100000 0 0 0 4 0 0
7 0 45000 0 0 0 0 17 -1 0 1 14 -9 0 0 250000 0 0 0 0 0 0
8 0 45001 0 0 0 0 17 -1 0 1 14 -9 0 0 250000 0 0 0 0 0 0
9 0 45000 0 0 0 0 17 -1 0 1 14 -10 0 0 250000 0 0 0 0 0 0
10 0 45000 0 0 0 0 17 -1 0 1 14 -9 53944 0 54200 0 -3600 0 0 0 0
11 0 45000 0 0 0 0 17 -1 0 1 14 -10 1086 0 110000 0 3600 0 0 0 0
POSES
export SDL_VIDEODRIVER=offscreen
for frame in {1..11}; do
  "$build/fa18-view" "$tmp/water" "$tmp/poses" "$frame" "$tmp/$frame.ppm" "$tmp/map"
done
python3 - "$tmp" <<'PY'
from pathlib import Path
import sys
root = Path(sys.argv[1])
with (root/'log').open() as stream:
    assert next(stream).strip() == 'fa18-flight 4'
    rows = [list(map(int, row.split())) for row in stream]
    # The tail follows all eight-word object records.
    states = [r[12 + 8*r[10]] for r in rows if r[0] >= 4000]
    assert {s & 0x70 for s in states} == set(range(0, 0x70, 16))
    assert {s & 0x80 for s in states} == {0, 128}
    assert {r[11 + 8*r[10]] for r in rows} == set(range(16))

phases = {}
for row in (root/'map').read_text().splitlines():
    words = row.split()
    if words[0] == 'mesh':
        model = int(words[1])
    if words[0] == 'when' and int(words[1]) & 0xf00:
        phases.setdefault(model, set()).add(int(words[2]))
assert set(phases) == {-9, -10, -13, 87}
for values in phases.values():
    assert values == {p << 8 | side for p in range(16) for side in (0, 0x8000)}

def pixels(frame):
    return (root/f'{frame}.ppm').read_bytes().split(b'\n', 3)[3]

assert len({pixels(i) for i in (1, 2, 3)}) == 3
amber = bytes.fromhex('dd9922')
assert pixels(4).count(amber) > pixels(3).count(amber) + 100
assert pixels(5) != pixels(6)
# A one-unit change of eye height moves the deck by a fraction of a
# pixel. Allow edge coverage changes, but no holes across the paint.
def paint(frame):
    image = pixels(frame)
    return {i for i in range(0, len(image), 3) if image[i:i+3] == b'\x66'*3}

a, b = paint(7), paint(8)
# At this range the tapered deck lines reach the one-pixel minimum.
# Both models cover about 2412 paint pixels at 720p.
assert len(a) > 2300 and len(a ^ b) < 60, (len(a), len(a ^ b))
assert paint(9) == a
# Oblique close-ups of opposite island walls. Each digit of 65 must
# form one connected stroke, including the horizontal bars.
for frame in (10, 11):
    image = pixels(frame)
    ink = {(x, y) for y in range(240, 480) for x in range(465, 815)
           if image[(y*1280+x)*3:(y*1280+x+1)*3] == b'\x77'*3}
    sizes = []
    while ink:
        stack = [ink.pop()]
        size = 0
        while stack:
            x, y = stack.pop()
            size += 1
            for point in ((x-1, y), (x+1, y), (x, y-1), (x, y+1)):
                if point in ink:
                    ink.remove(point)
                    stack.append(point)
        sizes.append(size)
    assert len(sizes) == 2 and min(sizes) > 600, (frame, sizes)
print('PASS: flight state, phase tables, gear, afterburner, radar and carrier paint')
PY
# A single horizontal mesh line centred in a 720p image should span
# two or three rows depending on subpixel placement. Use a legacy map
# to check that the renderer also scales existing exported geometry.
cat >"$tmp/line-map" <<'MAP'
fa18-scenery 3
mesh -5 1
L 9 2
-1000 0 0
1000 0 0
end
MAP
"$build/fa18-view" "$tmp/water" "$tmp/poses" 1 "$tmp/line.ppm" "$tmp/line-map"
python3 - "$tmp/line.ppm" <<'PY'
import sys
_, size, _, pixels = open(sys.argv[1], 'rb').read().split(b'\n', 3)
w, h = map(int, size.split())
rows = [i for i in range(h) if pixels[(i*w+w//2)*3:(i*w+w//2+1)*3] == bytes.fromhex('dd9922')]
assert 2 <= len(rows) <= 3 and rows[-1]-rows[0]+1 == len(rows), rows
print('PASS: scaled mesh line')
PY
