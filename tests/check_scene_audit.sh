#!/usr/bin/env bash
# SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
adf=${1:?usage: check_scene_audit.sh ORIGINAL.adf [fa18]}
bin=${2:-"$repo/build/fa18"}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy

run() {
  local scenario=$1 name=$2
  shift 2
  {
    awk '$1 <= 5715' "$repo/tests/scenarios/$scenario.txt"
    for i in 4000 4655 5200 5715; do echo "$i shot $tmp/$name-$i.ppm"; done
  } | sort -sn >"$tmp/script"
  "$bin" --renderer new --fast --det-timing --frames 5717 --script "$tmp/script" \
    --ram-hash 50 "$@" "$adf" >"$tmp/$name.log" 2>&1 || { tail "$tmp/$name.log"; exit 1; }
  grep '^\[ramhash\]' "$tmp/$name.log" >"$tmp/$name.hash"
  grep -q 'frame 5700 ' "$tmp/$name.hash"
}

unset FA18_SCENE_AUDIT
run free1 baseline
export FA18_SCENE_AUDIT=1
run free1 mapped
run free1 original --original-scenery
run mission7_combat mission
cmp "$tmp/baseline.hash" "$tmp/mapped.hash"
cmp "$tmp/mapped.hash" "$tmp/original.hash"
for i in 4000 4655 5200 5715; do
  cmp "$tmp/baseline-$i.ppm" "$tmp/mapped-$i.ppm"
done

python3 - "$tmp" <<'PY'
import sys
from pathlib import Path

def read(name):
    rows = []
    for line in (Path(sys.argv[1]) / (name + '.log')).read_text().splitlines():
        if not line.startswith('scene-audit '):
            continue
        print(name, line)
        counts, tags = line.split(' tags=')
        row = dict((key, int(value)) for key, value in
                   (field.split('=') for field in counts.split()[1:]))
        assert row['captured'] == row['replaced'] + row['retained']
        assert row['retained'] == sum(int(tag.split(':')[1]) for tag in tags.split())
        assert row['unscaled'] <= row['retained']
        rows.append(row)
    assert len(rows) == 4
    return rows

for mapped, original in zip(read('mapped'), read('original')):
    assert mapped['frame'] == original['frame']
    assert mapped['captured'] == original['captured']
    assert original['placements'] == original['replaced'] == 0
    assert mapped['placements'] > 0 and mapped['replaced'] > 0
    assert original['moving'] == 0 and mapped['moving'] >= 1
    # The rear cockpit view retains player-specific geometry.
    assert mapped['retained'] == (22 if mapped['frame'] == 5713 else 0)
assert all(row['moving'] >= 2 and row['retained'] == 0 for row in read('mission'))
print('PASS')
PY
