#!/usr/bin/env bash
# SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
adf=${1:?usage: check_runway_motion.sh ORIGINAL.adf [fa18]}
bin=${2:-"$repo/build/fa18"}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy
unset FA18_NO_SNAP FA18_POOL_ONLY FA18_NO_INTERPOLATION FA18_SHADOW_ALPHA

# Accelerate along the runway without the pitch input at 4400.
for mode in pool shadow full; do
  awk '$1 < 4400' "$repo/tests/scenarios/free1.txt" >"$tmp/script"
  for i in {4570..4589}; do echo "$i shot $tmp/$mode$i.ppm" >>"$tmp/script"; done
  (
    args=()
    if [[ $mode != full ]]; then args+=(--original-scenery); fi
    if [[ $mode == pool ]]; then export FA18_POOL_ONLY=1; fi
    "$bin" --renderer new "${args[@]}" --fast --det-timing --frames 4591 --script "$tmp/script" \
      --ram-hash 10 "$adf" >"$tmp/$mode.log" 2>&1
  ) || { tail "$tmp/$mode.log"; exit 1; }
  grep '^\[ramhash\]' "$tmp/$mode.log" >"$tmp/$mode.hash"
  grep -q 'frame 4590 ' "$tmp/$mode.hash"
done
cmp "$tmp/pool.hash" "$tmp/shadow.hash"
cmp "$tmp/pool.hash" "$tmp/full.hash"

python3 - "$tmp" <<'PY'
from pathlib import Path
import sys

# Measure the centre of the painted stripe across the near runway.
# Perspective can move it steadily. Count only travel beyond the net
# displacement, i.e. how far it oscillates back and forth.
def reversal(mode):
    rows = [[] for _ in range(60)]
    for frame in range(4570, 4590):
        with (Path(sys.argv[1]) / f'{mode}{frame}.ppm').open('rb') as f:
            assert f.readline().strip() == b'P6'
            w, h = map(int, f.readline().split())
            assert f.readline().strip() == b'255'
            data = f.read()
            assert len(data) == 3*w*h
        for y, samples in enumerate(rows, 385):
            middle = w * int(y*h/720) + w//2
            red = data[3*(middle-h//12):3*(middle+h//36):3]
            background = min(red)
            ink = [c - background for c in red]
            assert sum(ink) > 0, 'missing stripe'
            samples.append(sum(i*c for i, c in enumerate(ink))/sum(ink))
    return sum(sum(abs(a-b) for a,b in zip(r, r[1:])) - abs(r[-1]-r[0])
               for r in rows)/len(rows)

old, shadow, new = map(reversal, ('pool', 'shadow', 'full'))
print(f'Runway stripe excess lateral travel over 20 frames: {old:.2f} pool, {shadow:.2f} shadow, {new:.2f} independent pixels')
assert old > 0 and max(shadow, new) < old * .5
print('PASS')
PY
