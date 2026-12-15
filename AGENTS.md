# FA-18 Interceptor Port

## Goal
Reverse engineer the Amiga game F/A-18 Interceptor (1988, Electronic Arts / Intellisoft)
and port it to modern C++ with SDL2 for Linux (and other platforms).

## Source Material
- Original ADF from TOSEC: `FA-18 Interceptor (1988)(Electronic Arts).adf`
- **The ADF is not part of the repository and must not be committed.** Keep it
  outside the tree (or pass its path at runtime / to CMake). The runtime loads
  assets directly from the ADF — no unpack step is required.
- Disk contents (for reference): `F-18 Interceptor` (hunk executable, 331232
  bytes, 185 hunks, no overlays), `config`, `pix/{splsh,frnt5,inst5}` (ILBM),
  `text/*` (encoded game texts/data). `tools/adf.py list|extract|extract-one`
  can still dump the image if needed.
- NOTE: any `assets/` tree committed before Oct 2026 was a corrupt extraction
  (truncated executable, wrong config/text files). Docs written against it
  use file offsets that are still valid for the first 311832 bytes.

## Known Facts
- Developer: Bob Dinnerman (Intellisoft), music/sound Dave Warhol
- Hunk 0 (game flow, UI) and hunk 64 are compiled C (Lattice-style startup,
  `link a6` frames); hunks 4–77 are mostly hand-written 68000 assembly
  (3D engine, blitter primitives in hunk 73, Paula sound in hunks 74–77);
  hunks 80+ are C runtime and amiga.lib stubs (with symbols)
- All OS access goes through ~55 library stubs (exec, dos, graphics,
  intuition) plus keyboard/timer/gameport/input/audio devices
- Direct hardware access: blitter (line + fill), Paula, JOY0DAT/JOY1DAT/POTGOR
- Codewheel protection: bypassed exactly like JOTD's WHDLoad slave
  (`docs/whdload/F-18InterceptorHD.s`); WHDLoad PatchSeg offsets are offsets
  into the concatenated hunk payloads (`Machine::patch_address`)

## Architecture
- `src/m68k/` — 68000 interpreter (`cpu.cpp`) + ALU semantics (`ops.hpp`)
  shared with recompiled code. Validated with the SingleStepTests 68000
  suite: `build/cpu_sst <dir>/v1/*.json.bin`
  (https://github.com/SingleStepTests/m68000; only STOP differs, by the
  suite's prefetch-PC convention; address errors are not emulated)
- `src/amiga/` — machine model: NTSC scanline scheduler, copper + bitplane
  display, blitter (area/fill/line), Paula, ports; `hle.cpp` emulates the OS
  calls (line-A traps in fake library jump tables)
- `src/main.cpp` — SDL2 front end (video, audio, keyboard → raw keys,
  mouse, joystick/numpad, `--script` for automated runs)
- Hunks are loaded back to back at `LOAD_BASE` = $20000 (8-byte LoadSeg
  header per hunk); `tools/loadseg.py` and `tools/disasm.py` use the same
  layout, so disassembly addresses equal runtime addresses

## Remaster options (off by default; original behaviour untouched)
- `--renderer new`: OpenGL at the window's resolution and the display's
  frame rate, widescreen (`src/render/`, docs/new_renderer.md).  A second
  ("shadow") Machine re-runs the original scene and cockpit code on a copy
  of the game's memory for every presented picture, with camera and objects
  interpolated between two game frames; the leaf rasterisers record
  primitives, which are drawn in painter's order with the palette index in
  the stencil buffer.  The game is not affected.  Extend this pipeline
  rather than re-implementing game logic for rendering.  `--vr` shows it
  on a head-mounted display through OpenXR (docs/vr.md; optional at build
  time, `FA18_OPENXR`): head rotation on top of the game's camera, one
  display list per picture drawn once per eye, the game's screen as a
  picture where the original shows it (HUD symbols at infinity, the rest
  of the cockpit 0.7 m ahead, split by drawing routine:
  `Frame::overlay_hud`); the scene in stereo
  from each eye's position (`Prim::unit`: world units per captured
  vertex unit, 672 per metre).  Runs with SteamVR and Monado;
  `FA18_VR_SIM=yaw,pitch,roll[,fov,size,ipd_mm]` draws it without one (`tests/check_vr.sh ORIGINAL.adf`).  Check with
  `tests/check_new_renderer.sh ORIGINAL.adf`; `--renderer original` is the
  plain Amiga picture.  The `--hires` / `--gl` / `--gl-direct` layers
  described below are the older enhancement paths.
- Enhancements are runtime options, never part of the translated routines'
  default path, so the gate always runs the original behaviour.
- `--analog` (also in the debug menu): gamepad left stick drives pitch and
  horizontal steering analog. Both the native `process_control_input` and
  original 68000 PC hook `$256d2` call the same helper in `controls.cpp`
  immediately before the original reads of the player control bytes.
  Scripted runs ignore real pads; script command `analog <x> <y>|off`.
- `--hires N` (N=2..8): the 3D view is re-rendered at N times resolution
  from the original view-space polygons/lines (`src/native/hires.cpp`);
  the original rasteriser keeps running, so game state is identical.
  Observed via pc hooks (`Machine::add_pc_hook`) on $38c0c (polygons),
  $43a56/$4397c (lines), $44b50 (2D fills); compose() uses the hi-res
  layer where the game did not draw after the scene ended (HUD/cockpit
  stay low-res) and falls back to low-res for changes it could not
  explain. `FA18_HIRES_DEBUG=1` paints the fall-back pixels magenta.
- `--full-detail` (debug menu "Full detail", script `detail full|normal`):
  every object uses its nearest level of detail (the distance local
  -40(a6) of render_body/distant_body forced to 0, which also picks the near
  bands inside the polygon lists and the largest points), the terrain its
  full tile meshes without altitude thresholds; needs `--native on`.
- `--gl N`: like `--hires N`, but the 3D view is drawn with OpenGL
  (`src/native/gl_renderer.cpp`, docs/gl_renderer.md): the original's
  view-space primitives scaled to world units share a depth buffer, the
  ground (land plane, terrain water polygons, sky) is rebuilt in world
  space, so the horizon is exact; output goes through the same hi-res
  composition; flat colours only (GL 2.1 or GLES 2, `FA18_GLES=1`).
  Falls back to `--hires` without GL; headless runs need
  `SDL_VIDEODRIVER=offscreen`.
  `--widescreen` widens the projection without stretching its 4:3 centre;
  centre and side geometry now use the same capture (one raster-edge pixel
  can differ between differently sized GL framebuffers). `--render-fps
  120|180|240` attempts extra presentations of interpolated cached geometry
  between 60 Hz game frames; the original simulation and non-3D overlays
  are not accelerated. A delayed capture phase interpolates even when
  original 3D redraws occur at 15 Hz. Higher rates are best-effort: an
  expensive frame can miss its extra presentation deadlines. See
  `docs/gl_renderer_roadmap.md` for the remaining independent-compositor
  and cockpit work. Experimental `--gl-direct` opts into rendering to the
  visible OpenGL window instead of `glReadPixels` + CPU compositing + SDL
  texture upload. Its fragment shader composites separately uploaded 2D
  fallback, scanline palettes and double-buffered row mapping; it still
  relies on the original 2D drawing for the cockpit and HUD. Menus and
  screenshots fall back to SDL; the stats and `--fps` overlays render in
  the GPU compositor itself, anchored at the widescreen left edge. The
  original 3D rasterizer is not yet bypassed. Use `tests/check_gl_direct.sh`
  for parity validation.
  The original `pix/inst5` and `pix/frnt5` artwork is now decoded from the
  user's ADF into a native GL cockpit texture. Changed instrument pixels
  still use the Amiga screen as a dynamic overlay. Set
  `FA18_COCKPIT_NATIVE=0` to compare the prior compositing path, and run
  `tests/check_gl_cockpit.sh` to verify flight and Pause pixel parity.
  The five-digit fuel LCD is generated from the player's native fuel value;
  the original digit-writing PC $4744e latches redraws independently for
  the two screen buffers. The displayed row pointer selects its value,
  without reading the original digit pixels; an unobserved buffer retains
  the original foreground until its first captured redraw. Keep `$4744e`
  listed in `tools/recomp_hooks.txt` so recompiled blocks dispatch before
  the instrument writer instead of skipping this PC hook.
  `FA18_COCKPIT_FUEL_NATIVE=0` disables this native instrument alone;
  `FA18_COCKPIT_FUEL_DEBUG=1` traces it.
  At 2x–8x OpenGL resolution its five digits are antialiased native
  seven-stroke shapes over the reconstructed LCD background, in both CPU
  and GPU presentation. `FA18_COCKPIT_FUEL_HIRES=0` restores exact 3x5
  source glyphs; `tests/check_gl_fuel_vector.sh` bounds the changed pixels
  and checks RAM equivalence.
  The neighboring 4×23 fuel gauge draws a native green bar in the
  higher-resolution cockpit. It uses the same displayed-bank fuel latch
  as the digits and the original 23-row integer height conversion; the
  tick marks and 1× pixels are unchanged. Set
  `FA18_COCKPIT_FUEL_BAR_NATIVE=0` for the original pixel-size gauge and
  run `tests/check_gl_fuel_bar.sh` for its bounded/palette/GPU checks.
  Seven cockpit readouts are also reconstructed from the game's resident
  3x5 font, tracking the two Amiga screen buffers independently. The green
  altitude, airspeed, throttle/Mach, miles and magnification fields use
  font blitter `$47476` (pen 4 on 0). The two far-right ECM numbers use
  `$4744e` to clear bits in planes 0 and 2 (black pen 0 on purple pen 5).
  Neither branch reads original bitplane glyph pixels. Keep both writer
  addresses in `tools/recomp_hooks.txt`; `FA18_COCKPIT_READOUTS_NATIVE=0`
  disables the glyph layers, and `FA18_COCKPIT_TEXT_DEBUG=1` traces them.
  `tests/data/cockpit_dynamic.txt` exercises the new fields with F10
  throttle and nonzero airspeed, checked by `tests/check_gl_cockpit.sh`.
  Complete, recognised five-row writes for those seven readouts can now use
  antialiased native strokes at 2x–8x, without sampling source digit pixels.
  The background and ink remain the active scanline's copper pens (0/4 for
  green fields, 5/0 for purple/black ECM fields); incomplete/unknown rows
  retain their 3x5 source art. The GPU compositor encodes the readout
  strokes in its existing 2D layer, avoiding another texture/draw call.
  `FA18_COCKPIT_READOUTS_HIRES=0` keeps all seven displays pixel-exact;
  `tests/check_gl_readout_vector.sh` verifies changed-pixel bounds and
  unchanged emulated memory. `FA18_COCKPIT_READOUT_VECTOR_DEBUG=1` reports
  the first successful complete digit capture. The central cockpit radar
  contact is captured from original pen-5 writer `$4446a` independently
  for both screen banks, with colour from live copper pen 5. The source
  guide/marker stencil and a one-pixel check guard incomplete redraws:
  `FA18_COCKPIT_RADAR_NATIVE=0` restores source pixels, while
  `tests/check_gl_radar_vector.sh` validates moving contact, original writer
  capture in both banks, output bounds, RAM and CPU/direct-GPU parity.
  `FA18_RADAR_WRITER_DEBUG=1` traces the original contact writes.
  Flight HUD numbers have a separate native antialiased stroke pass. Their
  3x5 source glyph values (and five unit labels: `KT`, `FT`, `G`) are captured
  from the original font writer in both screen banks. Complete redraws take
  their ink from the active scanline's copper palette pen 13; incomplete or
  unobserved redraws fall back to decoding the original bitmap glyphs. The
  original HUD-frame visibility and background-contrast gates remain, so
  non-flight views and transitions retain original pixels.
  `FA18_HUD_PALETTE_REFERENCE=1` restores the earlier pixel-ink lookup;
  `tests/check_gl_hud_palette.sh` verifies matching images and emulated RAM.
  Heading ticks and aiming reticle likewise come from complete per-bank
  writer captures; their colours use copper pens 13 and 10 respectively,
  not the old source glyph pixels. `FA18_HUD_POINT_PALETTE_REFERENCE=1`
  restores pixel sampling for A/B checks, and
  `tests/check_gl_hud_point_palette.sh` verifies flight/Pause/bank parity.
  Completed per-bank HUD outline and reticle writer captures also let the
  compositor remove their exact original stroke footprints without reading
  the old bitmap's ink. Copper pen 5 supplies the erased crown/reticle
  backdrop. Unknown/partial captures retain the old source-colour stencil;
  `FA18_HUD_ERASE_BITMAP_REFERENCE=1` restores it for flight/Pause CPU and
  GPU/RAM parity in `tests/check_gl_hud_erase.sh`.
  Where the rails cross `pix/frnt5` at rows 138–144, complete writer capture
  restores the ADF's original opaque cockpit palette indices through the live
  copper palette, without reading the two neighbouring framebuffer pixels.
  Unobserved screen banks retain the fallback. Set
  `FA18_HUD_RAIL_ART_BITMAP_REFERENCE=1` to recover the neighbour average and
  run `tests/check_gl_hud_rail_art.sh` to check the bounded changes and RAM.
  Double-buffered 3D-to-screen row selection is now shared by the CPU and
  direct GPU compositors. Both show a completed scene row even if the flight
  flag temporarily clears; invalid transition rows extend the last scene
  without inheriting unrelated EHB bits. The live copper palette must be
  preserved for **all 200 original cockpit/centre rows**. Only the new
  widescreen side bands reuse the 3D viewport's last copper row below its
  bottom edge. `FA18_GL_COPPER_GLOBAL_CLAMP_REFERENCE=1` restores the former
  GPU-only lower-screen palette clamping for diagnosis. Test selection with
  `gl_scene_rows_test` and check real GPU/CPU and RAM parity via
  `tests/check_gl_scene_rows.sh`. ADF-backed runtime testing is outstanding.
  The same verified HUD-frame capture can now paint the complete nonblack
  `pix/frnt5` nose silhouette (x=16..303, y=133..144) from native ADF indices
  and the displayed copper row, independent of old bitplane content. Its
  black background is deliberately **not** treated as opaque: unpainted
  cells retain scene and other foreground composition. Unobserved/stale
  HUD-frame banks fall back to the previous bitplane match. Set
  `FA18_COCKPIT_FRONT_BITMAP_REFERENCE=1` to restore that match, and use
  `FA18_COCKPIT_FRONT_DEBUG=1` and `tests/check_gl_cockpit_front.sh` for a
  bounded ADF screenshot / direct-GPU / RAM comparison. This test has not
  yet been run here against the full game binary.
  Fixed structural regions of the lower `pix/inst5` panel are also painted
  directly from ADF indices (including opaque black cells), after both a
  completed HUD-frame writer and the displayed screen bank's fuel redraw
  establish that the cockpit is present. The attitude, radar, LCD, switches
  and surrounding dynamic areas still fall back to their source bitplanes.
  `FA18_COCKPIT_PANEL_BITMAP_REFERENCE=1` restores old per-pixel matching;
  `FA18_COCKPIT_PANEL_DEBUG=1` counts native cells. Use
  `gl_cockpit_panel_test` and `tests/check_gl_cockpit_panel.sh` to check the
  static source region, flight/Pause/bank transitions, GPU/CPU parity and RAM.
  **Corrected static ownership:** only the outer top/bottom border, x=0..3
  and x=125..132 are currently proven safe. The tempting x=190..226 region
  is a moving red/blue artificial horizon, and x=311..319 includes dynamic
  purple status cells; neither must be painted unconditionally. Set
  `FA18_COCKPIT_DYNAMIC_AUDIT=1` for per-bank ADF/index/RGB mismatch counts
  and bounds for six remaining instrument zones every 200 frames. It is
  read-only. `gl_cockpit_dynamic_audit_test` and
  `tests/check_gl_cockpit_dynamic_audit.sh` check the classification and
  unchanged renderer/game RAM.
  The full ADF-backed dynamic-audit replay has not yet been verified here.
  An **experimental, opt-in** artificial-horizon layer now captures the
  original `$44de4` projected sea polygon for each framebuffer bank. Set
  `FA18_COCKPIT_GLOBE_NATIVE=1` to repaint only the original 358-cell
  red/blue ADF stencil using the captured integer edge and displayed-row
  copper pens 1/5; `FA18_COCKPIT_GLOBE_DEBUG=1` logs redraws. The original
  globe remains the default, because up to two outline-edge cells differ
  in the measured rolling/touchdown replay and inverted attitudes remain
  unverified. Keep `$44de4` in `tools/recomp_hooks.txt`; verify the source
  blit independently via `tests/check_globe_writer_probe.sh ORIGINAL.adf`,
  and check the masked native compositor via
  `tests/check_gl_globe_native.sh ORIGINAL.adf`.
  For the next moving-horizon investigation,
  `FA18_COCKPIT_BLIT_TRACE=1` attributes original area/line blitter writes
  to their `BLTSIZE` PC, drawing/display bank, bitplane and exact changed
  pixels in the left-attitude, horizon-globe and far-right status zones.
  It is read-only and intentionally does not replace the moving instrument.
  `panel_blit_trace_test` checks edge-word bit attribution;
  `tests/check_gl_cockpit_blit_trace.sh ORIGINAL.adf` checks that enabling
  the trace leaves framebuffer and RAM hashes unchanged.
  `FA18_COCKPIT_CPU_TRACE=1` separately attributes 68000/HLE bus writes
  (1/2/4-byte stores) in the same three instrument zones, including the
  active/display bank and per-site pixel bounds. The prior **unscripted**
  `$45350` `$F0` blitter trace only saw a bulk copy on frame 377; use a
  scripted **flight** replay to observe dynamic writers. CPU records
  are touched bytes, not proven changed bits (the bus callback runs after
  the write). It also prints the original blitter sites and changes no
  game memory. Use `tests/check_gl_cockpit_cpu_trace.sh ORIGINAL.adf`.
  The debugging-only **Ctrl+B** / Graphics > Amiga blitter switch suppresses
  all original area/line blitter destination writes (or set
  `--no-amiga-blitter` at launch). It retains pointer shifts, minterm
  computation, cycle accounting, BLTZERO and blitter IRQ so the game can
  advance. It also masks all original bitplane display reads to zero,
  so stale cockpit/menu artwork vanishes immediately without erasing the
  underlying chip RAM. The mask reverses on re-enable; suppressed writes
  still change guest RAM and must **never** be used for native parity gates.
  It renders a red status line via both SDL and direct GPU, and a window
  title warning. Script `blitter off|on` and
  `tests/check_amiga_blitter_toggle.sh ORIGINAL.adf` exercise it, including
  screenshot differences while the bitplanes are blanked.
  The independent **Ctrl+Shift+B** / Graphics > Amiga bitplanes switch
  (`--no-amiga-scanout` or script `scanout off|on`) blanks only display
  bitplane data; every original blitter/CPU write still executes. Unlike
  Ctrl+B, it preserves emulated RAM hashes and can be used to quantify
  remaining original-image dependence with `tests/check_gl_scanout.sh`
  and `tools/scanout_diff.py`. The comparison is pixel sensitivity, not
  a complete classification of who rendered each coincident colour.
  **Ctrl+Alt+B** (or `--hide-amiga-region REGION`, script
  `scanout-region REGION`) masks only one source-screen rectangle while
  leaving all other bitplanes visible. Available regions are `none`,
  `upper-screen`, `front-cockpit`, `lower-panel`, `left-attitude`, `fuel`,
  `radar`, `globe`, `readouts` and `status`. The mask is applied after the
  bitplane DMA read, so game RAM and register/pointer evolution are intact.
  `tests/check_gl_scanout_region.sh ORIGINAL.adf [region]` checks ADF-backed
  screenshot sensitivity and unchanged RAM hashes.
  The first isolated moving-globe geometry lives in
  `src/cockpit/globe_model.hpp` (outside the translation-only `src/native/`
  directory). It is **not** called by the renderer yet. The original 68000
  headless scripted replay proves a four-plane live colour index remap
  (ADF red/blue 17/21 become copper pens 1/5) and three exact horizontal
  positions of the 358-cell globe fill. Original `$44d08`/`$451ac` plane-2
  blits operate on both screen banks. The original call at `$213a8` enters
  the `$44c42` rectangle routine once per four frames in a bank-only replay;
  its low-level stack, source alternation and displayed row keys are checked.
  `FA18_GLOBE_WRITER_REGS=4470:4490:80` enables read-only register tracing.
  `FA18_GLOBE_SOURCE_WATCH=4420:4500:128` traces the `$283d2` screen-bank
  selector toggles and `$4417c`/`$44182` pointer updates; these are **not**
  the producer of the moving attitude pattern.
  The rolling replay also proves a transient -1/+1 pixel shift of the
  *entire cockpit panel* at frames 4488/4492; matching 910 surrounding
  pixels independently confirms the globe's 351 visible cells move with
  the panel. The boundary-fitting tool aligns the stencil rather than
  treating it as occlusion or part of the globe angle mapping. Set
  `FA18_GLOBE_PANEL_ANCHOR=4484` for this read-only panel alignment probe.
  A no-roll control replay reproduces the shift with zero bank and
  pitch, so it is not caused by the roll maneuver. It is descending,
  however: at frame 4484 the altitude reaches 750, setting the grounded
  `$80` player-state bit and view-sequence mode 1. Original `$39b06`
  writes forward offsets -40/+40/0/0 to `$5ac10`; `$44c42` consumes them.
  The four mode tables at `$39ade` are recovered and binary-verified:
  modes 1/3 use [-1,+1,0,0], modes 2/4 their inverse. In this replay it
  is a **touchdown shake**, not an engine compressor stall. This camera
  motion must be kept separate from the globe's attitude geometry. A
  read-only two-bank source-bitplane trace isolates `$45368`'s 254–282-bit
  lower-panel base rewrite from `$44c42`'s roll-sensitive 33–35-bit draw
  (one bit when level). `$44c42` reads the -40/+40/0 shake values at code
  frames 4480/4484/4488; the displayed panel moves -1/+1/0 rows two redraw
  intervals later at 4488/4492/4496. Set
  `FA18_GLOBE_STAGE_TRACE=4472:4500:60` for read-only call-boundary counts,
  or add `FA18_GLOBE_STAGE_INSNS=1` for the `$45368` instruction trace and
  `FA18_GLOBE_STAGE_MAPS=1` for both source-bank pen maps. The actual
  attitude-angle producer is **still unknown**.
  See `docs/cockpit_globe.md` for the
  evidence and unresolved full-roll timing/angle mapping. Validate the pure
  C++ tests, `tests/check_globe_asset.py ORIGINAL.adf`, and
  `tests/check_globe_writer_probe.sh ORIGINAL.adf` before live OpenGL
  integration. The normal full native gate still applies to any later
  changes within `src/native/`.
  The twelve 3x5 HUD digits, five unit labels, and eleven compass marks now
  erase their original writer footprints with scanline copper backdrops as
  well. Captured numeric values map to the **original** source font rows,
  independently of the new seven-stroke shapes. Only complete captures in
  an active HUD-frame bank use this path; other banks use the original bitmap
  stencil. `FA18_HUD_TEXT_ERASE_BITMAP_REFERENCE=1` restores bitmap erasure;
  compare CPU/GPU pixels and RAM with `tests/check_gl_hud_text_erase.sh`.
  The native Pause heading has a cached high-resolution coverage texture:
  colour comes from the live copper palette pen 9 (not hardcoded amber), and
  the original 5x7 font writer's per-bank captured ink count gates visibility,
  including before the first draw. Copper pen 5 supplies its title-rectangle
  backdrop. A verified native five-segment HUD outline remains valid during
  Pause even after its flight-redraw freshness window. Separate
  `FA18_PAUSE_TITLE_BITMAP_REFERENCE`, `FA18_PAUSE_BACKDROP_REFERENCE` and
  `FA18_HUD_FRAME_BITMAP_REFERENCE` switches restore the original bitmap
  gates for A/B checks. `tests/check_gl_pause_panel_copper.sh` verifies the
  Pause stages and RAM parity; `tests/check_gl_direct.sh` checks GPU/CPU parity.
  `FA18_HUD_DIGITS_NATIVE=0` restores all the old HUD glyphs;
  `FA18_HUD_LABELS_NATIVE=0` disables only the labels.
  The compass tape's five alternating major/minor ticks and central index
  are separately reconstructed from a complete 11-pixel screen stencil,
  including moving tick phase; `FA18_HUD_HEADING_NATIVE=0` disables them.
  `FA18_HUD_DIGITS_DEBUG=1` prints accepted cells. Run
  `tests/check_gl_hud_digits.sh`, `tests/check_gl_heading.sh` and
  `tests/check_gl_direct.sh` when changing the flight HUD compositor.

- `--game-speed N` (debug menu Controls, script `gamespeed N`): percent of
  real time; 100 = 7.2 fps in flight, where position change matches the
  displayed knots (1 unit = 5/1024 ft, one frame = 48 units per knot);
  200 = the game's own 15 fps cap.  Default 100, but 200 for `--script`
  replays (keeps the gate and replay timings; `--native off` ignores it).  Waits after the original
  limiter (flow.cpp `pace_game_speed`); docs/frame_timing.md.

- `--text-pace` (debug menu "Text pacing", script `textpace on|off`):
  the text stream $478f2 at stock A500 pace: menu passes of game_frame
  (no frame limiter there) limited to 3 per vblank, in flight stepped at
  most every 100 ms (flow.cpp); frame limiter, what is per-frame vs
  wall-clock, and the >15 fps analysis in docs/frame_timing.md.

- `--stats` (debug menu "Stats overlay", script `stats on|off`): overlay
  with mission, player (position, altitude/speed/fuel in cockpit units,
  attitude, weapons, damage), flight-log counters and the scenario
  records (`src/stats_overlay.cpp`); read-only. With it on, script `shot
  F` also writes `F.stats.ppm` with the overlay.
- `--fps` (debug menu "Graphics > FPS counter", script `fps on|off`):
  measured window presentations per second, independent of the selected
  60/120/180/240 Hz target. The first second reads zero while accumulating.
- Debug menu: gamepad Start button (keyboard: Insert) pauses and opens
  Graphics (3D resolution, widescreen, render FPS, detail and stats),
  Controls (analog steering and keyboard/controller help), Extras (Mesh
  Viewer and text pacing), **Save states >** and **Load states >**
  browsers (unlimited `.sav` files in `<save dir>`). New
  saves get unique names; old `stateN.sav` files remain compatible. Entries
  describe the saved RAM (mission, cell, altitude, speed, kills/targets),
  and overwrites ask for confirmation. Save states are applied at the
  top of the game's main loop ($27d50), the only point where all state is
  in RAM/registers; script commands `savestate N`, `loadstate N`, `menu`
  retain their legacy numeric paths for test automation.

## Tools
- `tools/adf.py list|extract` — OFS ADF reader
- `tools/hunks.py` — hunk table; `tools/loadseg.py` — relocated flat image
- `tools/disasm.py` — annotated disassembly (needs m68k objdump:
  `nix build nixpkgs#pkgsCross.m68k.buildPackages.binutils`)
- Automated runs: `SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ./build/fa18
  --fast --script s.txt --frames N`; script lines are
  `<frame> key <name|hex rawkey> [down|up|tap]`, `joy udlrf`, `mouse dx dy`,
  `shot file.ppm`, `quit` (frame may be `+N` relative)
- Object models: debug menu → Mesh viewer, or `./build/fa18 --mesh-dump DIR
  <adf>` (summary + one PPM per model LOD); format in docs/mesh_format.md
- World database (static object maps, section scripts, mission spawns,
  routes, zones): `./build/fa18 --world-dump FILE <adf>` writes it as text,
  `--world FILE` plays with an edited copy (sections left out keep the
  original); format and limits in docs/world_format.md (src/native/world.cpp)
- Mission win/fail conditions, result codes, kill counting and debrief
  texts: docs/missions.md
- Ground, sea and sky (terrain water tiles, zone tables, sky quad, view
  transform): docs/ground_sea_sky.md, decoder src/native/terrain.cpp;
  `./build/fa18 --map-dump FILE.ppm <adf>` draws a top-down map

## Emulator (reference)
- FS-UAE is available for comparing behaviour (`console_debugger = 1`,
  F12+D). Older docs refer to its Slow RAM ($00C00000) addresses; see
  docs/live_symbols.md.

## Workflow
- See TODO.md for current status and next steps.
- Commit directly to the git repository (small, descriptive commits).
- Only one agent works in this repository at a time (or use separate git
  worktrees); uncommitted changes of another agent leak into your builds.

## Native C++ translation rules (src/native/)
The goal is readable C++ that is *exactly* equivalent to the original
routines. Every commit touching src/native/ must pass the gate:

    tests/check_native.sh            # must print PASS

It runs all scenarios with `--native on` and `--native off` in
deterministic timing and compares memory hashes every 50 frames, then runs
`--native verify` (per-call comparison). In a recompiled build it also
checks that `--interpret` gives the same memory as the recompiled code
(`FA18_SKIP_INTERP=1` skips that step). Never commit on a failure; never
commit with a routine disabled "for now" without saying so in TODO.md.
`run_scenarios.sh` checks that each replay reaches its scripted `quit`,
retrying bounded incomplete runs. It writes completion-verified SHA-256
digests for the entire RAM-hash stream and screenshot, which
`compare_runs.sh` uses to avoid transiently truncated logs in the shared
workspace. This compares the same full histories, not merely a prefix.

- Translate from the assembly of the *patched* program (`tools/disasm.py`
  and `tools/loadseg.py` apply the codewheel bypass and the delay() trap
  exactly like `Machine::boot`; the bytes in the ADF executable differ, e.g.
  the store of $5aba4 at $21a80 is a NOP). Ghidra pseudo-C
  (tools/ghidra) is only a reading aid — it drops code after calls it
  thinks never return and cannot read Lattice switch tables.
- Exact 68000 semantics: `bset/bclr/bchg/btst` on memory are byte
  operations (bit n of the byte at the address = high byte of a word
  variable); `cmp`/branch signedness (bcs/bhi/bls unsigned, blt/bgt signed);
  `move.w` into d0 keeps the upper word; Lattice passes shorts as 32-bit
  stack slots.
- Translate the whole routine. No placeholders like "rest stays original
  for now" unless the remaining part is called as original code.
- Conventions: compiled C routines (`link a6`) use `NATIVE_C` with typed
  parameters; invoke_native reproduces their link/movem frame and saved
  registers, and `call_c` leaves registers as the callee left them, so
  leftover-register and caller-frame tricks of the original keep working.
  Assembly routines that change registers their callers can see must use
  `NATIVE_ASM` and set those registers (see stick_v/joy_fire_down).
  Mark a routine `verify = true` only if it has no OS side effects.
  Assembly callees often consume *leftover registers* of the compiled C
  code that calls them (e.g. $2e7e2 ends in the key tail $2ef98 which reads
  the key code from d0). When native C code calls such a routine, set the
  registers as the original code had them (find out with
  `FA18_REGS=addr,count ... --native off`, which logs all registers when
  execution reaches addr, and by comparing FA18_CALLTRACE/FA18_WATCH runs).
  To inspect RAM fields on the same entry without touching the emulated bus,
  add `,address:width` fields (`b`, `w`, `l`) after the count, e.g.
  `FA18_REGS=44686,20,5a9e0:w,5ac4c:w,5ac4e:w`.
- The polygon-op handlers ($32ffa-$35f48) live in `ops_body.inc`, compiled
  by ops.cpp (live machine) and by mesh_ops.cpp (the mesh viewer's offline
  decoder, `mesh_emu.hpp`).  Use only unqualified helpers there (cpu(),
  rd*/wr*, call_c, asmr), no `native::` names or globals.hpp variables.
- Name game variables in globals.hpp (`Var<T>`); `vars.hpp` has raw
  size-typed accessors. A `Var` converts to its *value*; use `.ptr()` for
  its address and `.get()` when assigning one Var to another (`a = b` is a
  compile error: it would copy the address, not the value).
- Debugging a failure: `tests/ramdiff.sh SCENARIO FRAME DIR` (first
  differing bytes), `FA18_NATIVE_ONLY=name1,...` / `FA18_NATIVE_SKIP=...`
  to bisect routines, `FA18_VERIFY_ALL=1` (with `--native verify`: check
  every call, not just the first 200), `FA18_CALLTRACE=from,to,file` to diff the order of
  routine entries, `FA18_POISON` to find routines reading registers they
  were not given.

## Build

```
nix develop
cmake -B build && cmake --build build
./build/fa18 /path/to/FA-18\ Interceptor\ (1988)(Electronic\ Arts).adf
```

Or plain CMake with system SDL2. The ADF is a **runtime** argument only; it is
not needed to configure or compile. Without an original executable at build
time the binary uses the 68000 interpreter. To also enable static recompilation,
optionally pass `-DFA18_EXE=/path/to/F-18 Interceptor` (or `-DFA18_ADF=...` to
extract it once for the recompiler). The ADF is never installed or committed.

### Checks

```
nix flake check
# or only the native gate:
nix build .#checks.x86_64-linux.native
```

`checks.build` always builds the package (interpreter-only without the ADF).

`checks.native` runs `tests/check_native.sh` inside the normal Nix sandbox.
The original ADF is a `pkgs.requireFile` input (not committed). Add it once:

```
cp "FA-18 Interceptor (1988)(Electronic Arts).adf" fa18-interceptor.adf
nix-store --add-fixed sha256 fa18-interceptor.adf
```

(Store path names cannot contain spaces; the content hash is what matters.)
If the file is missing from the store, the build fails with that instruction.


## License
GPLv3+ for new code. Original game is abandonware but respect IP; this is an
RE / educational port. Game data is not redistributable.
