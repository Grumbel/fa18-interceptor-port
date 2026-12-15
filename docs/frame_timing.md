# Frame timing, text pacing and frame rate

How the game paces itself, why texts run too fast in the port, and what a
frame rate above 15 fps would take.  Addresses are runtime addresses
(LOAD_BASE $20000).

## The game frame ($2112c)

The main loop calls `game_frame` ($2112c, native in flow.cpp) once per
pass.  It has two paths, selected by `in_flight` ($5aa8d):

- **In flight** (3D view): input, state machine, simulation, drawing, then
  the frame limiter `$3987e` and the 8-frame window update `$399f6`.
- **Menus and other text screens** (`in_flight == 0`): only input, the
  state machine, sound update `$24aa8`, `FreeSprite`, `$3fba6`.  **No frame
  limiter**: the loop runs as fast as the CPU allows.

Both paths end with the text stream `$478f2` (menu texts, briefings, the
cockpit message line).  It advances by one step per call.

## Frame limiter ($3998c)

`$3987e` reads the system time (`$28e5c`: timer.device TR_GETSYSTIME, copied
to `$5adea` seconds / `$5adee` micros) and then busy-waits in `$3998c`:

    ms = time since $5adf2/$5adf6            ; start of the 8-frame window
    $5ae02 = ms
    loop while ms / ((frame_counter & 7) + 1) < table_3959a[$5abb6]

`table_3959a` holds 1000/n ms (−1, 1000, 500, 333, 250, 200, 167, 143, 125,
111, 100, 91, ..., 67); `$5abb6` is set to 15 (`$2d2f6`).  So frame k of
an 8-frame window cannot finish before (k+1)×67 ms: a 15 fps cap with
catch-up inside the window.  `$399f6` runs every 8th frame
(`frame_counter & 7 == 7`), stores 800000/ms (fps×100) in `$5adde` (read
only at `$46782`) and starts the next window.

### What uses real time

Almost nothing.  The simulation advances a **fixed step per frame**: no
routine scales by the frame duration (`$5ae02` and `$5adde` have no other
readers).  Physics, AI, weapons and the frame-counted timers
(`frame_counter` $5abd2, countdowns like the message hold `$5aa3c`) all
step once per frame.  Below the cap the game simply runs slower (a stock
A500 manages 6–8 fps in flight, so the original runs at roughly half
speed in flight).  The wall-clock exceptions:

- `$39910`: once per second (when `$5adea` changes) the countdowns
  `$5ab7c`, `$5ab7d`, `$5ab7e`, `$5ab89`, `$5ab82` and the `$5ab81` ramp.
- `$398b2`: ms accumulator `$5ae08`; sets bit 6 of `$5abc6` every 10 s.
- flight time for the log, pauses (`$5adea` vs `$5ac0c`, `$5abfc`,
  `$5ac04`, run_game_state in flow.cpp).

## Why texts run too fast in the port

Measured in the mission6_1 scenario, calls of `$478f2`:

| path | stock A500 (`--speed 1 --native off`) | default (`--speed 4`, native) |
|---|---|---|
| menus | ~3 per vblank (180/s) | ~48 per vblank |
| in flight | 5–10/s (one per frame) | 15/s |

The menu path has no limiter, so its pace depends on emulated CPU speed,
and native routines take no emulated cycles at all.  In flight the
stream is paced by the frame rate, which is twice the original.

## Text pacing (`--text-pace`)

Remaster option, off by default (debug menu "Text pacing", script
`textpace on|off`), in `game_frame` (flow.cpp):

- menu path: at most 3 passes per vertical blank (the stock A500 rate).
  Counted per vblank because emulated time does not advance while native
  code runs; the third pass idles until the next vblank.
- in flight: `$478f2` is called only if at least 100 ms have passed since
  the last call (every 2nd frame at 15 fps, every frame at 10 fps and below,
  i.e. the A500's rate).  The state machine waits for messages to finish
  (`$5aad8` < 0); that wait just gets longer.

## Game speed (`--game-speed`)

Remaster option in **percent of real time**: 100 % = 7.2 game frames/s in
flight (debug menu Controls > Game speed cycles 25/50/75/100/150/200 %,
script `gamespeed N`, `--game-speed N` for 1–200).  The default is 100 %
for interactive play; `--script` replays default to 200 %, so their
frame timings and the native gate stay as written (`--native off` would
not apply the cap).  200 % adds no cap: the game's own 15 fps limiter,
really ≈208 % of real time.
With `game_speed` < 200, `game_frame` (flow.cpp, `pace_game_speed`) waits
after the original limiter `$3987e` until 1 / (7.2 fps × game_speed/100)
has passed since the previous frame (a running deadline, so short stalls
are caught up, but at most one period).  The wait is emulated time
(`idle_until`), like the original busy wait, so audio and vblanks keep
running; the wall-clock timers above stay real time, as on the A500.  The
`--renderer new` interpolation keeps the picture smooth at the lower
simulation rate.  Native game frame only (`--native off` ignores it);
menus are paced separately (`--text-pace`).  Measured in the
cockpit_dynamic replay: 15.15 / 7.29 / 3.60 game frames/s at 200 / 100 /
50 %.

### World units and the real-time frame rate

- **Position** (object record +20/+24/+28, x / altitude / z, 32-bit):
  1 unit = 5/1024 ft ≈ 1.49 mm (672 per metre, `render::kUnitsPerMetre`),
  the same on all three axes.  The scale is the game's own: the HUD
  read-out at `$47080` prints `ALT:` as `((+24 >> 10) * 5)` with the unit
  label `FT` (`asr.l #7; asr.l #3; ×5`), so the altimeter counts 5 ft per
  1024 units.  (The same routine prints `HDG:` as `(+104 >> 3) / 10`, i.e.
  28800 units per turn, and `SPD:` at `$470f2` as `|+110| / 12` with the
  label `KT`.)  Horizontal: frame-to-frame deltas of +20/+28
  equal those of the camera eye `$5ad5a`/`$5ad62` (sector × 2^22 +
  offset), and `-$5ad5e` is +24 plus a constant eye height, so the
  horizontal and vertical scales agree.
- **Airspeed** (record +110, word): 12 × the knots on the airspeed
  indicator (`$470f2`; `--stats` divides by 12).
- **Integration**: every game frame the position advances by the velocity
  vector +62/+66/+70 (|Δpos| / |velocity| = 1.0001), and |velocity| ≈ 4 ×
  (+110) (median 3.99; the vector is built from rotated, truncated
  components).  So one frame covers 4 × 12 = 48 units per knot =
  0.234375 ft per knot.
- **Real time**: 1 kt = 1.68781 ft/s, so the game's distances match the
  displayed airspeed at 1.68781 / 0.234375 = **7.2013 frames/s**
  (`Machine::kRealTimeFps`).  A least-squares fit of distance per frame
  against airspeed gives 7.22 fps in the airborne mission6_1 replay (960
  frame pairs, every 100 kt band from 0 to 1000 kt within 7.1–7.6) and
  7.22 fps in the free1 ground roll (560 pairs).  The 15 fps cap therefore
  runs the game at ≈2.08× real time; the stock A500's 6–8 fps in flight
  was roughly real time.  (Reading the gauge as mph instead of knots
  would give 6.26 fps, ≈42 % of the cap.)

The JOTD WHDLoad slave (docs/whdload/F-18InterceptorHD.s, "speed
regulation fix" by paraj, off with Custom3) is a fixed cap of the same
kind: patched in at PL offset `$08286`, it waits for at least 4 vblanks
per in-flight frame (12.5 fps on PAL, ≈174 % of real time) and in text
screens for one vblank every 5th pass.  So on fast Amigas the game also
runs faster than on a stock A500.

Not done: a dt-based simulation (see below).

## Higher frame rates

Raising the cap (`$5abb6` = 30, or skipping the wait in `$3998c`) would
not give smoother 15 fps-speed gameplay: since everything steps per
frame, the whole game would run 2× (or more) faster, except for the few
wall-clock timers above.  A dt-based simulation would mean rewriting
every per-frame integration in the 3D engine and AI (hunks 4–77), with no
reference to check against.  Not realistic.

What could work is **render-side interpolation**: keep the simulation at
15 Hz and draw 60 Hz frames in between with the `--gl` renderer:

- **Camera reprojection** (most of the benefit): re-render the last
  frame's world-space scene with a camera interpolated between the last
  two simulation frames.  Interpolating costs one simulation frame of
  latency (67 ms); extrapolating avoids it but overshoots in turns.  Camera
  rotation is what makes flight look choppy, so this alone helps a lot.
- **Object motion**: the renderer gets primitives, not object ids, so
  moving objects (other aircraft, missiles) would need to be matched
  between frames, e.g. through the object list (docs/object_list.md),
  and their primitives tagged with the object.  Without that they keep
  stepping at 15 Hz on top of a smooth camera.
- **HUD and cockpit** stay 15 Hz (they are the original 2D drawing).
- The game state stays exactly as with the original, so the gate is
  unaffected; the work is in the GL renderer and the hi-res composition.

Estimated effort: medium to large; not started.
