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
for name in baseline recording; do
  args=()
  if [[ $name == recording ]]; then args=(--flight-log "$tmp/flight"); fi
  "$build/fa18" --fast --det-timing --frames 4510 --ram-hash 50 \
    --script "$repo/tests/scenarios/aero_all.txt" "${args[@]}" "$adf" >"$tmp/$name.log" 2>&1
  grep '^\[ramhash\]' "$tmp/$name.log" >"$tmp/$name.hash"
  grep -q 'frame 4500 ' "$tmp/$name.hash"
done
cmp "$tmp/baseline.hash" "$tmp/recording.hash"

# Playback receives only terrain and simulation records. No display list.
export SDL_VIDEODRIVER=offscreen FA18_SCENE_AUDIT=1
for time in 4000 4480 4482.5 4484; do
  "$build/fa18-view" "$tmp/water" "$tmp/flight" "$time" "$tmp/$time.ppm" 2>"$tmp/$time.log"
  grep -q 'water_triangles=1393 captured=0 replaced=0 retained=0' "$tmp/$time.log"
done
python3 - "$tmp" <<'PY'
import sys
from pathlib import Path
root = Path(sys.argv[1])
def view(time):
    header, size, maximum, rgb = (root / f'{time}.ppm').read_bytes().split(b'\n', 3)
    assert (header, size, maximum) == (b'P6', b'1280 720', b'255')
    assert len(rgb) == 1280 * 720 * 3
    return rgb
sky, land, sea = bytes.fromhex('444477'), bytes.fromhex('115511'), bytes.fromhex('003366')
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
print('PASS')
PY
