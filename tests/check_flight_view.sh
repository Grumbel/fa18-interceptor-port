#!/usr/bin/env bash
# SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
adf=${1:?usage: check_flight_view.sh ORIGINAL.adf [build-directory]}
build=${2:-"$repo/build"}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
"$build/fa18" --terrain-dump "$tmp/water" "$adf"
"$build/fa18" --scenery-dump "$tmp/map" "$adf"
test "$(grep -c '^mesh [0-9]' "$tmp/map")" = 95
test "$(grep -c '^mesh -' "$tmp/map")" = 16
test "$(grep -c '^place ' "$tmp/map")" = 496
# The distant road header ends before X. Its first vertex must not
# affect scale, and coincident scratch vertices contribute no geometry.
grep -A10 '^mesh 93 ' "$tmp/map" >"$tmp/road"
diff -u "$tmp/road" - <<'EOF'
mesh 93 2
T 12 6
-2107648 0 -1566976
2092544 0 2108160
2107648 0 2091264
2107648 0 2091264
-2092544 0 -1583872
-2107648 0 -1566976
L 7 2
2097152 0 2097152
-2097152 0 -1572864
EOF
for name in baseline recording; do
  args=()
  if [[ $name == recording ]]; then args=(--flight-log "$tmp/flight"); fi
  "$build/fa18" --fast --det-timing --frames 4510 --ram-hash 50 \
    --script "$repo/tests/scenarios/aero_all.txt" "${args[@]}" "$adf" >"$tmp/$name.log" 2>&1
  grep '^\[ramhash\]' "$tmp/$name.log" >"$tmp/$name.hash"
  grep -q 'frame 4500 ' "$tmp/$name.hash"
done
cmp "$tmp/baseline.hash" "$tmp/recording.hash"
awk '$1 == 3998 && $9 == 0 && $10 == -5 && $11 > 0 && $12 == 14 && $13 == -9 {found=1} END {exit !found}' "$tmp/flight"

# Playback receives only terrain and simulation records. No display list.
export SDL_VIDEODRIVER=offscreen FA18_SCENE_AUDIT=1
for time in 4000 4480 4482.5 4484; do
  "$build/fa18-view" "$tmp/water" "$tmp/flight" "$time" "$tmp/$time.ppm" 2>"$tmp/$time.log"
  grep -q 'water_triangles=1393 captured=0 replaced=0 retained=0' "$tmp/$time.log"
done
# Follow the actual player on the runway and inverted in flight.
for time in 4000 4482.5; do
  "$build/fa18-view" "$tmp/water" "$tmp/flight" "$time" "$tmp/chase$time.ppm" "$tmp/map" --chase \
    2>"$tmp/chase$time.log"
  grep -q 'captured=0 replaced=0 retained=0 unscaled=0 moving=2' "$tmp/chase$time.log"
done
# Remove only the ground pattern and compare the low-altitude view.
sed '/^detail$/,$d' "$tmp/map" >"$tmp/no-detail"
echo end >>"$tmp/no-detail"
"$build/fa18-view" "$tmp/water" "$tmp/flight" 4000 "$tmp/smooth.ppm" "$tmp/no-detail" --chase \
  2>"$tmp/smooth.log"
# Sample the sun outside the glare cone from two positions, then turn toward it.
cat >"$tmp/sun" <<'EOF'
fa18-flight 1
1 273926156 100000 279254192 -6010 10800 0 17
2 273526156 300000 279454192 -6010 10800 0 17
3 273526156 300000 279454192 -4090 6000 0 17
4 273526156 300000 279454192 -4650 10800 0 17
5 273526156 300000 279454192 -4090 10800 0 17
6 273526156 300000 279454192 -5010 10800 0 17
7 273526156 300000 279454192 -5370 10800 0 17
EOF
for time in 1 2 3 4 5 6 7; do
  "$build/fa18-view" "$tmp/water" "$tmp/sun" "$time" "$tmp/sun$time.ppm" 2>"$tmp/sun$time.log"
done
# Move an aircraft across a fixed camera, then remove it for comparison.
cat >"$tmp/crossing-flight" <<'EOF'
fa18-flight 2
1 273926156 100000 279254192 0 0 0 17 1 10 -7 273946156 101280 279320000 0 0 0
3 273926156 100000 279254192 0 0 0 17 1 10 -7 273906156 101280 279320000 0 0 0
4 273926156 100000 279254192 0 0 0 17 0
EOF
for time in 1 2 3 4; do
  "$build/fa18-view" "$tmp/water" "$tmp/crossing-flight" "$time" "$tmp/plane$time.ppm" \
    "$tmp/map" 2>"$tmp/plane$time.log"
  grep -q 'captured=0 replaced=0 retained=0' "$tmp/plane$time.log"
done
# Isolate structures from the runway and from the shoreline. The second
# camera looks along the suspension bridge from south of the near span.
grep -vE '^place (45|46|47|48|73|74|86|87|91|92) ' "$tmp/map" >"$tmp/no-buildings"
grep -vE '^place (32|33) ' "$tmp/map" >"$tmp/no-bridge"
printf 'fa18-flight 1\n1 %d 80000 %d 0 0 0 17\n' $((1091072*256)) $((1146000*256)) >"$tmp/approach"
for pair in flight:4000:airfield:map flight:4000:runway:no-buildings \
            approach:1:bridge:map approach:1:shore:no-bridge; do
  IFS=: read -r log time name map <<<"$pair"
  "$build/fa18-view" "$tmp/water" "$tmp/$log" "$time" "$tmp/$name.ppm" "$tmp/$map" 2>"$tmp/$name.log"
  grep -Eq 'placements=[1-9][0-9]* water_triangles=1393 captured=0 replaced=0 retained=0' "$tmp/$name.log"
done
# Approach both joins of the three-section low bridge from the south.
# Camera and geometry are in world units, map origins in units of 256.
for joint in 41 39; do
  if [[ $joint == 41 ]]; then x=1033052; z=1086406; else x=1038834; z=1084424; fi
  printf 'fa18-flight 1\n1 %d 80000 %d 0 0 0 17\n3 %d 80000 %d 0 0 0 17\n' \
    "$((x*256))" "$(((z-1400)*256))" "$((x*256))" "$(((z-1000)*256))" >"$tmp/crossing"
  for time in 1 2 3; do
    "$build/fa18-view" "$tmp/water" "$tmp/crossing" "$time" "$tmp/$joint-$time.ppm" \
      "$tmp/map" 2>"$tmp/$joint-$time.log"
    grep -q 'captured=0 replaced=0 retained=0' "$tmp/$joint-$time.log"
  done
done
# Inspect the suspension towers, bend, truss and descending approach.
# Frame numbers here are model types. Look north from 1400 map units away.
echo 'fa18-flight 1' >"$tmp/spans"
while read -r type x z; do
  echo "$type $((x*256)) 120000 $(((z-1400)*256)) 0 0 0 17" >>"$tmp/spans"
done <<'EOF'
34 1070016 1144896
35 1063936 1150464
36 1062496 1151056
37 1061500 1151352
38 1059400 1151810
EOF
for type in {34..38}; do
  "$build/fa18-view" "$tmp/water" "$tmp/spans" "$type" "$tmp/span$type.ppm" \
    "$tmp/map" 2>"$tmp/span$type.log"
  grep -q 'captured=0 replaced=0 retained=0' "$tmp/span$type.log"
done
printf 'fa18-scenery 1\nplace 32 0 0\nend\n' >"$tmp/invalid"
if "$build/fa18-view" "$tmp/water" "$tmp/flight" 4000 "$tmp/bad.ppm" "$tmp/invalid" 2>"$tmp/error"; then
  exit 1
fi
grep -q 'invalid scenery file' "$tmp/error"
python3 - "$tmp" <<'PY'
import sys
from pathlib import Path
root = Path(sys.argv[1])
# The offline decoder traverses both facing branches. Confirm that each
# deck quad survives exactly once and the type 39 crest has both rows
# of supports (16 piers plus four longitudinal lines).
with (root / 'map').open() as source:
    deck = {}
    roads = 0
    for line in source:
        if not line.startswith('mesh '):
            continue
        _, model, batches = line.split()
        t = int(model)
        if t in (89, 90) or 93 <= t <= 116:
            for _ in range(int(batches)):
                kind, pen, count = next(source).split()
                verts = [tuple(map(int, next(source).split())) for _ in range(int(count))]
                if kind == 'T':
                    assert pen == '12' and len(verts) % 6 == 0
                    for i in range(0, len(verts), 6):
                        corners = set(verts[i:i+6])
                        assert len(corners) == 4
                        if t == 89 and (2768*256, 0, 3176*256) in corners:
                            continue  # square next to the first road
                        width = min(((x-u)**2 + (z-v)**2)**0.5 / 256
                                    for x,_,z in corners for u,_,v in corners if (x,z) != (u,v))
                        assert 82 < width < 91, (t, width)
                        roads += 1
            continue
        if not 32 <= t <= 41:
            continue
        assert int(batches) <= 7, (t, batches)
        deck[t] = lines = 0
        for _ in range(int(batches)):
            kind, pen, count = next(source).split()
            if kind == 'T' and int(pen) == (3 if t >= 39 else 12):
                deck[t] += int(count)
            if kind == 'L':
                lines += int(count)
            for _ in range(int(count)):
                next(source)
        if t == 39:
            assert lines == 40
    assert roads == 40, roads
    assert [deck[t] for t in range(32, 42)] == [12, 12, 6, 12, 6, 6, 6, 12, 6, 12], deck

def view(time):
    header, size, maximum, rgb = (root / f'{time}.ppm').read_bytes().split(b'\n', 3)
    assert (header, size, maximum) == (b'P6', b'1280 720', b'255')
    assert len(rgb) == 1280 * 720 * 3
    return rgb
sky, land, sea = bytes.fromhex('444477'), bytes.fromhex('115511'), bytes.fromhex('003366')
# The aircraft stays centred. Its shadow must stay on the ground
# instead of rotating underneath the inverted aircraft.
for time in (4000, 4482.5):
    image = view(f'chase{time}')
    region = [image[k:k+3] for y in range(230,460)
              for k in range((y*1280+470)*3, (y*1280+810)*3, 3)]
    assert region.count(bytes.fromhex('555555')) > 1500
    black = region.count(bytes(3))
    assert black > 7000 if time == 4000 else black < 1000
smooth, detailed = view('smooth'), view('chase4000')
marks = [(smooth[k:k+3], detailed[k:k+3]) for k in range(0, len(smooth), 3)
         if smooth[k:k+3] != detailed[k:k+3]]
assert len(marks) > 30
assert set(marks) == {(land, bytes(3)), (sea, bytes.fromhex('888888'))}
# Sum the solid angles of bright pixels. A fixed pixel disc would
# lose nearly half its apparent area when viewed off axis.
def solar_area(image):
    fx, fy = 480 * 168/128, 324 * 252/128
    return sum((1 + ((x-638)/fx)**2 + ((y-322)/fy)**2)**-1.5 / (fx*fy)
               for i in range(0, len(image), 3) if image[i] > 245
               for y, x in [divmod(i//3, 1280)])

solar = view('sun1')
assert solar == view('sun2')
area = solar_area(solar)
assert 0.006 < area < 0.0066, area
assert abs(solar_area(view('sun3')) / area - 1) < 0.02
# Bright centre, darker limb and a halo outside the sphere.
row = 3 * (606*1280 + 638)
assert solar[row+1] > solar[row+3*26+1] > solar[row+3*34+1] > sky[1]
# The entire picture washes out, including corners far from the halo.
# Sample at 16, 11.5 and 7 degrees. The old fade was still clear at 16.
outer, middle, inner = (view(f'sun{i}') for i in (7, 6, 4))
for i in (0, 1279, 719*1280, 720*1280-1):
    assert solar[3*i:3*i+3] == sky
    assert 95 < outer[3*i] < 115
    assert 150 < middle[3*i] < 175
    assert 205 < inner[3*i] < 230
assert view('sun5') == bytes([255]) * len(solar)
empty = view('plane4')
for i, (left, right) in enumerate([(300, 500), (550, 730), (780, 980)], 1):
    image = view(f'plane{i}')
    xs = [k//3 % 1280 for k in range(0, len(image), 3) if image[k:k+3] != empty[k:k+3]]
    assert len(xs) > 200 and left < min(xs) < max(xs) < right, i
level = view(4000)
assert level[:3] == sky and level[-3:] == land
# Inverted at the top of the loop. The horizon moves through the short
# pitch wrap, with a visible shoreline above it.
rows = []
for time in (4480, 4482.5, 4484):
    rgb = view(time)
    assert rgb[:3] == land and rgb[-3:] == sky and rgb.count(sea) > 1000
    rows.append(next(y for y in range(720) if rgb[y*3840:y*3840+3] == sky))
assert rows[0] < rows[1] < rows[2], rows
assert view('runway').count(bytes.fromhex('333333')) > 10000
assert view('runway').count(bytes.fromhex('777777')) > 1000
for full, reduced in [('airfield', 'runway'), ('bridge', 'shore')]:
    a, b = view(full), view(reduced)
    assert sum(x != y for x, y in zip(a, b)) > 1000, full
# A continuous pen-3 deck crosses every column near the join, and
# grows in apparent width through the interpolated middle sample.
for joint in (41, 39):
    widths = []
    for time in (1, 2, 3):
        rgb = view(f'{joint}-{time}')
        widths.append(min(sum(rgb[k:k+3] == b'\x11'*3 for k in range(3*x, len(rgb), 3840))
                          for x in range(500, 781)))
    assert 5 < widths[0] < widths[1] < widths[2], (joint, widths)
# Each view must contain a broad pen-12 surface across the centre.
# Allow narrow columns where towers and cables obscure the deck.
for t in range(34, 39):
    rgb = view(f'span{t}')
    coverage = [sum(rgb[k:k+3] == b'\x33'*3 for k in range(3*x, len(rgb), 3840))
                for x in range(540, 740)]
    assert sum(coverage) > 800 and sum(bool(c) for c in coverage) >= 180, t
print('PASS')
PY
