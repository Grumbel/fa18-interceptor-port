#!/usr/bin/env bash
# Integration test of --vr without a headset (needs the user's original ADF
# and an offscreen OpenGL context; not part of the fast ctest run).
#
# FA18_VR_SIM gives a fixed head and puts both eyes' pictures side by side
# into the window.
#
#  1. Head straight: every pixel of the original picture is seen in the
#     direction the original's projection gives it (sky, ground, HUD and
#     instrument panel), in both eyes.
#  2. Head turned: the view turns the other way; the panel leaves the
#     picture, sky and ground remain.
#  3. Stereo: with the eyes apart, sky and HUD symbols (at infinity) are the
#     same in both eyes, the runway is not, and the left eye sees it further
#     right; the cockpit (0.7 m ahead) is shifted the same way, by more.
#  4. The game is not affected: the RAM hashes equal the original renderer's.
#
# The OpenXR session itself is not covered; try it with any runtime, e.g.
# Monado's simulated headset (docs/vr.md).
set -euo pipefail

if [ "$#" -lt 1 ]; then
  echo "usage: $0 ORIGINAL.adf [fa18-executable]" >&2
  exit 2
fi
repo=$(cd "$(dirname "$0")/.." && pwd)
adf=$1
bin=${2:-"$repo/build/fa18"}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy

args=(--det-timing --fast --frames 4010 --script "$repo/tests/scenarios/free1.txt" --ram-hash 50)
FA18_VR_SIM=0,0,0,90,640,0 "$bin" --vr "${args[@]}" --screenshot 4000 "$tmp/ahead.ppm" "$adf" >"$tmp/ahead.log" 2>&1
FA18_VR_SIM=135,-12,0,90,640,0 "$bin" --vr "${args[@]}" --screenshot 4000 "$tmp/aft.ppm" "$adf" >"$tmp/aft.log" 2>&1
FA18_VR_SIM=90,0,0,90,640,0 "$bin" --vr "${args[@]}" --screenshot 4000 "$tmp/right.ppm" "$adf" >"$tmp/right.log" 2>&1
FA18_VR_SIM=0,60,0,90,640,0 "$bin" --vr "${args[@]}" --screenshot 4000 "$tmp/up.ppm" "$adf" >"$tmp/up.log" 2>&1
# Face the sun in free1 at frame 4000.
FA18_VR_SIM=107,51,0,90,640,64 "$bin" --vr "${args[@]}" --screenshot 4000 "$tmp/sun.ppm" "$adf" >"$tmp/sun.log" 2>&1
# eyes 1 m apart, so that the runway's disparity is a few pixels
FA18_VR_SIM=0,0,0,90,640,1000 "$bin" --vr "${args[@]}" --screenshot 4000 "$tmp/stereo.ppm" "$adf" >"$tmp/stereo.log" 2>&1
# a real eye distance for the cockpit
FA18_VR_SIM=0,0,0,90,640,64 "$bin" --vr "${args[@]}" --screenshot 4000 "$tmp/cockpit.ppm" "$adf" >"$tmp/cockpit.log" 2>&1
"$bin" --renderer original "${args[@]}" --screenshot 4000 "$tmp/orig.ppm" "$adf" >"$tmp/orig.log" 2>&1

# The same seat lighting should reach the desktop and both eye images.
"$bin" --renderer new "${args[@]}" --screenshot 4000 "$tmp/lit.ppm" "$adf" >"$tmp/lit.log" 2>&1
python3 - "$tmp/orig.ppm" "$tmp/ahead.ppm" "$tmp/right.ppm" "$tmp/up.ppm" "$tmp/stereo.ppm" "$tmp/cockpit.ppm" "$tmp/aft.ppm" "$tmp/sun.ppm" "$tmp/lit.ppm" <<'EOF2'
import sys

def ppm(path):
    data = open(path, 'rb').read()
    parts = data.split(b'\n', 3)
    w, h = map(int, parts[1].split())
    px = parts[3]
    return w, h, lambda x, y: tuple(px[(y * w + x) * 3:(y * w + x) * 3 + 3])

ow, oh, orig = ppm(sys.argv[1])
assert (ow, oh) == (320, 200), (ow, oh)
w, h, ahead = ppm(sys.argv[2])
_, _, right = ppm(sys.argv[3])
_, _, up = ppm(sys.argv[4])
_, _, stereo = ppm(sys.argv[5])
_, _, cockpit = ppm(sys.argv[6])
_, _, aft = ppm(sys.argv[7])
E = 640                      # an eye's picture, 90 degrees wide and high
assert w == 2 * E and h >= E, f'window is {w}x{h}'
top = (h - E) // 2
# Both eyes must be completely white, excluding the mirror's letterbox.
sun = open(sys.argv[8], 'rb').read().split(b'\n', 3)[3]
assert sun[top*w*3:(top+E)*w*3] == bytes([255]) * (E*w*3)

def eye_pixel(x, y):
    """Centre of the original's pixel (x, y) in an eye that looks straight ahead."""
    cx = (x + 0.5) / 160 - 1                 # the original's clip coordinates
    cy = 1 - (y + 0.5) / 100
    tan_right = cx * 128 / 168               # row scales 168, 252, 128 in flight
    tan_up = (cy - 0.105) / 0.9 * 128 / 252
    return int((tan_right + 1) / 2 * E), top + int((1 - tan_up) / 2 * E)

sky = orig(20, 10)
ground = orig(20, 120)
assert sky != ground
bad = []
for eye in (0, 1):
    # sky and ground (the panel's small pixels are compared in bulk below)
    for x, y in [(20, 10), (300, 20), (160, 5), (20, 120), (300, 125)]:
        ex, ey = eye_pixel(x, y)
        if ahead(eye * E + ex, ey) != orig(x, y):
            bad.append((eye, x, y, ahead(eye * E + ex, ey), orig(x, y)))
if bad:
    sys.exit(f'FAIL: head straight: pixels differ from the original picture: {bad}')
dw, dh, desktop = ppm(sys.argv[9])
def panel_pixel(x,y):
    width = dh * 4 // 3
    return desktop((dw-width)//2 + int((x+.5)*width/320), int((y+.5)*dh/200))
same = total = 0
for y in range(150, 199):
    for x in range(1, 319):
        # an original pixel is 1.5 pixels here: only those within one colour
        c = panel_pixel(x, y)
        if any(panel_pixel(x + dx, y + dy) != c for dx in (-1, 0, 1) for dy in (-1, 0, 1)):
            continue
        ex, ey = eye_pixel(x, y)
        total += 1
        same += ahead(ex, ey) == c
if total < 2000 or same < total * 0.97:
    sys.exit(f'FAIL: instrument panel matches only {same}/{total} pixels')
# beyond the original's picture: sky above, the console below the panel
if ahead(E // 2, top + 40) != sky:
    sys.exit('FAIL: no sky above the original picture')
if ahead(E // 2, top + E - 5) != (16, 20, 24):
    sys.exit('FAIL: no console below the instrument panel')
# mono: both eyes show the same
diff = sum(ahead(x, y) != ahead(E + x, y) for y in range(top, top + E, 7) for x in range(0, E, 7))
if diff:
    sys.exit(f'FAIL: mono, the eyes differ in {diff} sampled pixels')

# stereo: what is at infinity is the same in both eyes ...
for x, y in [(20, 10), (300, 20), (160, 5)]:
    ex, ey = eye_pixel(x, y)
    if stereo(ex, ey) != stereo(E + ex, ey) or stereo(ex, ey) != orig(x, y):
        sys.exit(f'FAIL: stereo, sky at ({x},{y}) differs')
# ... the runway (rows just below the horizon) is not; the left eye sees it
# further right: find the shift that matches the rows best
_, hy = eye_pixel(0, 95)
_, ly = eye_pixel(0, 125)
rows = range(hy, ly)
def mismatch(shift):
    return sum(stereo(x, y) != stereo(E + x - shift, y) for y in rows for x in range(40, E - 40))
base = mismatch(0)
best = min(range(-12, 13), key=mismatch)
if base == 0 or best <= 0:
    sys.exit(f'FAIL: stereo, the runway has no disparity (mismatch {base}, best shift {best})')

# the HUD's symbols and the sky inside its frame: at infinity, the same in
# both eyes and as without stereo
hx0, hy0 = eye_pixel(110, 42)
hx1, hy1 = eye_pixel(210, 80)
hud = [(x, y) for y in range(hy0, hy1) for x in range(hx0, hx1)]
marks = sum(ahead(x, y) != sky for x, y in hud)
hud_diff = sum(cockpit(x, y) != cockpit(E + x, y) or cockpit(x, y) != ahead(x, y) for x, y in hud)
if marks < 50 or hud_diff:
    sys.exit(f'FAIL: stereo, HUD symbols ({marks} pixels) differ between the eyes in {hud_diff} pixels')
# the cockpit 0.7 m ahead: the left eye sees it further right than the
# head's centre does, the right eye further left
_, py0 = eye_pixel(0, 150)
_, py1 = eye_pixel(0, 198)
def panel_mismatch(eye, shift):
    return sum(cockpit(eye * E + x, y) != ahead(x - shift, y) for y in range(py0, py1, 2) for x in range(60, E - 60, 2))
# expected: half the eye distance over 0.7 m, in pixels (E / 2 per unit of
# tangent); the panel's enlarged pixels land on other output pixels after a
# fractional shift, so the best shift only halves the mismatch
expect = 0.032 / 0.7 * E / 2
shifts = []
for eye in (0, 1):
    s = min(range(-40, 41), key=lambda d: panel_mismatch(eye, d))
    shifts.append(s)
    if panel_mismatch(eye, s) > panel_mismatch(eye, 0) * 0.7:
        sys.exit(f'FAIL: stereo, eye {eye}: the panel is not the shifted panel '
                 f'(shift {s}: {panel_mismatch(eye, s)} vs {panel_mismatch(eye, 0)} unshifted)')
if abs(shifts[0] - expect) > 2 or abs(shifts[1] + expect) > 2:
    sys.exit(f'FAIL: stereo, panel shifts {shifts}, expected +-{expect:.1f}')

# head turned right by 90 degrees: horizon in the middle, no panel
ex, ey = eye_pixel(60, 170)
panel = sum(right(x, y) == ahead(x, y) and ahead(x, y) not in (sky, ground, (0, 0, 0))
            for y in range(py0, py1, 3) for x in range(90, E - 90, 3))
if right(E // 2, top + 40) != sky or right(E // 2, top + E - 40) == sky or panel > 50:
    sys.exit(f'FAIL: head turned right: sky {right(E // 2, top + 40)}, panel pixels {panel}')
# Look through the windscreen bow and back at the ADF wing over the sill.
if up(E // 2, top + 40) != sky or up(E // 2, top + E // 2) != sky:
    sys.exit('FAIL: sky obstructed overhead')
def coverage(view, colour):
    return sum(view(x, top + y) == colour for x in range(0, E, 2) for y in range(0, E, 2))
if coverage(up, (56, 67, 75)) < 200 or coverage(aft, (133, 142, 149)) < 300:
    sys.exit('FAIL: missing canopy bow or aircraft wing')
print(f'head straight: panel {same}/{total} pixels as the lit desktop; turned and raised head ok; '
      f'stereo: runway {best} pixels further right in the left eye (eyes 1 m apart); '
      f'with 64 mm the HUD is the same in both eyes, the panel shifted by {shifts[0]} / {shifts[1]} pixels')
EOF2

for run in ahead aft right up stereo cockpit; do
  if ! diff <(grep -a 'ram hash\|\[hash\]' "$tmp/$run.log") <(grep -a 'ram hash\|\[hash\]' "$tmp/orig.log") >/dev/null; then
    echo "FAIL: --vr changed the game's memory ($run)" >&2
    exit 1
  fi
done
if ! grep -aq 'hash' "$tmp/ahead.log"; then
  echo "FAIL: no RAM hashes were logged" >&2
  exit 1
fi
echo "PASS"
