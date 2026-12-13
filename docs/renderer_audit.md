# Can the flight renderer run from state alone?

**Standalone playback can draw terrain, mapped scenery and rigid scenario models.**
Every interactive flight picture in the new renderer
requires a second machine to run the game's scene code. OpenGL owns the
rasterization. The port owns only part of the scene construction. Neither
a native C++ translation of a draw routine nor a corrected vertex recovered
from a draw call counts as independent construction here.

The acceptance test is to give a separate process immutable decoded assets,
two time-stamped simulation snapshots, a presentation time and an optional
head pose. It must produce a picture without executing game routines, reading
a framebuffer, consuming a recorded display list or calling a running
machine. The user's disk remains the source of data. The game can still run
as the simulation and as a separate reference for tests.

## Standalone terrain playback

Build the desktop OpenGL targets and record one flight. Keep both asset
files local like the disk they came from. Export water and scenery
separately, then run the simulation with the
original renderer and record player and scenario poses at game-frame entry.

```sh
cmake -B build
cmake --build build --target fa18 fa18-view
./build/fa18 --terrain-dump /tmp/water.txt "$ADF"
./build/fa18 --scenery-dump /tmp/scenery.txt "$ADF"
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ./build/fa18 --fast --det-timing \
  --script tests/scenarios/aero_all.txt --frames 4510 --flight-log /tmp/flight.txt "$ADF"
SDL_VIDEODRIVER=offscreen FA18_SCENE_AUDIT=1 ./build/fa18-view \
  /tmp/water.txt /tmp/flight.txt 4482.5 /tmp/shoreline.ppm /tmp/scenery.txt
```

The last command samples time in emulated video frames and writes a
1280×720 PPM. Omit the final argument for terrain alone. Frame 4000 shows the low, level view.
At 4482.5 the aircraft is inverted above the shoreline. The audit reports
the newer sample time, 1,393 water triangles and zero captured primitives
on the reference disk.

Append `--chase` after the scenery file to inspect the recorded player
aircraft. The camera rides 42 metres behind and 9 metres above the
aircraft in its local frame. It follows rolls and has no terrain
collision. This view needs a version 3 recording with a player template.

* `fa18-flight 4` rows contain frame, absolute X/Y/Z in world units,
  pitch, heading, bank (28,800 units per turn) and seat code. Version 3 adds
  the player slot and template ID (zero for unknown). Then come the
  object count and up to 16 groups of slot, negative template ID,
  absolute X/Y/Z, pitch, heading and bank. Version 4 appends the
  16-step frame phase, the player animation word and one animation
  word per object in that order. The discrete values are held between
  samples. Older recordings default to state zero. The forward view omits
  the player model. Version 1 rows end at the seat code. The adapter
  samples at $2112c before the simulation update, at most once per video
  frame. It never needs a rasterizer hook. Use one continuous flight per
  recording. There are no discontinuity markers for resets or teleports.
* `fa18-terrain 1` stores full-detail water polygons. Each row has grid
  (N or F), tile row and column, vertex count and integer X/Z pairs in
  world units. The final line is `end`. The backend triangulates these in
  world space and selects the detailed near grid in the overlapping area.
* `fa18-scenery 4` stores 95 static mesh types, 16 scenario templates
  (IDs −1 through −16) and 496 map placements
  on the reference disk.
  The reader also accepts versions 1–3. In version 4 a batch may
  start with `when MASK VALUE NX NY NZ D`. The plane is evaluated in
  local world units before comparing the masked state with VALUE.
  See [model animation](model_animation.md) for the field layout.
  The exporter uses the existing offline model
  decoder, which executes translated polygon handlers during export.
  It resolves pavement and paint colours and triangulates the nearest
  detail level once. Each `mesh TYPE BATCHES` contains batches of triangles
  (T), ground shadow triangles (S), lines (L) or points (P) with palette index, vertex count and local
  XYZ triples in world units. Each `place TYPE X Z` uses map units (256
  world units). An optional `detail` block stores the 32×32 distance
  lookup, six triangles and three lists of ground marks. Each list has a
  count and radius followed by X/Z and mark kind. The file ends with `end`. Playback selects placements
  within 20 km and requires a 24-bit depth buffer for scenery.
* [flight.cpp](../src/render/flight.cpp) interpolates positions and takes
  the shortest quaternion arc between attitudes. It rotates the seat
  offset into world space before adding it to the player position. No
  stored camera, view matrix or screen pixels enter the viewer. It rejects
  times outside the recording and interpolation between different seats.
* [fa18-view](../tools/flight_view.cpp) links the flight reader, shared GL
  backend and SDL. Game-dependent map selection and model loading live in
  [scenery.cpp](../src/render/scenery.cpp), outside that target. The
  viewer uses a fixed daytime palette, forward cockpit projection and
  land backdrop. Open-ocean selection, game-specific external cameras, animated model parts, effects,
  cockpit and HUD are still missing. No fallback image is used.

Run `tests/check_flight_view.sh ORIGINAL.adf [build-directory]` to compare
RAM histories with recording enabled and disabled, then check the horizon,
shoreline and interpolation across the angle wrap. The test checks runway
and paint colours and removes buildings and suspension bridge placements
in separate views to confirm their visible contribution. CTest's `flight_view`
also exercises the format and camera math without an ADF or GL context.

## Dependency inventory

| Stage | What the port implements | What still requires the game |
|---|---|---|
| Frame boundary | Interpolation and presentation scheduling | Live PC hooks at $4217c and $43306 capture a machine image and the final game camera. Flight eligibility also depends on the latest shadow snapshot. |
| Camera | Rotation interpolation, precision correction, widescreen, head tracking and stereo projection | Shadow view setup, camera placement, view effects and original row scales. A final view matrix from a previous game draw is already derived render state. |
| Sky, land and sea | Hemisphere, fixed pen-9 solar disc, land background, decoded water meshes, clipping and shading | Shadow camera and backdrop flags, live palette. The shadow runs the old horizon and terrain routines for side effects before the original sun draw, which is retained in the verification trace only. |
| Mapped scenery | Map positions, deduplication, range test, world transforms, decal ordering and depth rendering | The offline model decoder executes translated polygon handlers. The shadow still traverses these models. A type tag suppresses their captured primitives. |
| Scenario models | Position, attitude, slot matching and depth rendering | Mission template assignment and offline mesh decoder. The shadow handles unmatched models and cockpit views of the player. |
| Ground marks | Disk tables, selection, stereo projection and stencil operations | The shadow still executes $3c1bc and supplies the detail setting. |
| Effects | Some vertices are reconstructed at higher precision. GL expands strokes and triangulates polygons. | Game visibility, dispatch, draw streams, conditional geometry and primitive order. Correcting a captured vertex still requires that the original emitted it. |
| Occlusion and haze | GPU projection, depth tests, fog and palette resolution | Captured primitives seed depth even for independently placed meshes. Unknown units cannot supply depth. Masked operations are approximated as opaque for depth. |
| Colour and overlays | GL compositing, VR separation and placement | Live scanout palettes. The shadow reruns 2D routines against two backgrounds, reads the planes and infers coverage. Menus and failed flight builds can use the live bitmap. |

Trace the call chain in [main.cpp](../src/main.cpp) from `present_new` and
the VR presentation through [Shadow::Impl::run](../src/render/shadow.cpp)
to [GlScene::Impl::scene](../src/render/gl_scene.cpp). The shadow installs
hooks for polygon, line, plot, fill, projection and transform routines and
uses a native object observer. `Frame` is a backend input containing the
results of that work. Saving it would only enable display-list playback.
The older `--hires`, `--gl` and `--gl-direct` paths also consume captures.

The same distinction applies at load time. The world and terrain readers
parse data. [mesh_viewer.cpp](../src/native/mesh_viewer.cpp) builds models
using [mesh_ops.cpp](../src/native/mesh_ops.cpp), which compiles
`ops_body.inc` against an emulated register file. This avoids live draw
hooks during import but still runs translated game logic. Explicit box
placements are an example of geometry with neither dependency.

## Measured coverage

On the reference disk, `--world-dump` gives 512 raw entries of 95 types.
All 95 types have independent geometry. Removing exact duplicates
and the rounded far origins of types 33 and 117 leaves 496 placements.
These are counts of records, with no weighting for screen area, frame time,
or visibility. A single moving aircraft can dominate a view.

Run `tests/check_scene_audit.sh ORIGINAL.adf [fa18]` for the measurements
below. The test compares four screenshots with the diagnostic off and on,
checks RAM histories and repeats free flight with `--original-scenery`.
Set `FA18_SCENE_AUDIT=1` for one stderr line per scene submission per eye.
The frame number identifies the newer simulation snapshot, which can
precede the screenshot request. All counts precede GPU clipping.

| Replay | Shot | Snapshot | Placements in range | Shadow primitives | Suppressed | Retained | Retained body tags (type × count) |
|---|---:|---:|---:|---:|---:|---:|---|
| free1 | 4000 | 3998 | 66 | 177 | 177 | 0 | — |
| free1 | 4655 | 4653 | 69 | 226 | 226 | 0 | — |
| free1 | 5200 | 5199 | 73 | 167 | 167 | 0 | — |
| free1 | 5715 | 5713 | 73 | 161 | 139 | 22 | 0 × 22 |
| mission7_combat | 4000 | 3999 | 66 | 72 | 72 | 0 | — |
| mission7_combat | 4655 | 4654 | 69 | 156 | 156 | 0 | — |
| mission7_combat | 5200 | 5200 | 78 | 417 | 417 | 0 | — |
| mission7_combat | 5715 | 5715 | 66 | 202 | 202 | 0 | — |

The separate `moving` count reports submitted scenario instances before
clipping. Each free flight snapshot submitted one. The mission snapshots
submitted two, two, two and three.

All eight submitted 1,393 water triangles separately. Every retained
primitive in this sample belonged to the player aircraft in the rear
cockpit view. The other seven snapshots used no captured 3D geometry.
These counts exclude the cockpit, HUD and palette. With `--original-scenery` all four free-flight capture totals
were identical and suppression fell to zero. This demonstrates that the
replacement step saves no original scene traversal.

## Roads, bridges and visibility

Ground patches and roads draw before airfield pavement and markings.
Distant models use map units directly. Their six-byte headers have no
scale field. The original startup routine at $397e8 generates 40
road sections from the endpoint pairs in the 26 road models. The
exporter reconstructs the fixed-point length estimate and the two
skewed offsets, then completes each parallelogram. All 120 generated
vertex pairs matched the initialized game memory at frame 2230 of
`aero_all`. The renderer draws pen-12 surfaces and pen-7 lines.

Types 32 and 33 use independently placed
suspension spans. Types 34–38 form eight sections on either side of a
type 70 hill. The near and far A maps agree exactly on all eight origins.
Their nearest models provide pen-12 deck quads, with two quads for the
bend in type 35. The standalone playback test checks surface coverage in
five views across the towers, bend, truss and descending approach.

Types 39–41 form a third bridge in the far A map. The original $8040
instructions produce five pen-3 deck quads, two on each sloping section
and one on the level section. The [offline decoder](mesh_format.md)
now returns a successful draw after capturing a line or polygon. This
allows the rest of each list to run, including the supports on the far
side of the type 39 crest. No deck reconstruction from lower detail
levels is needed.

The third bridge’s map origins are rounded. At the 41/40 join, corresponding
edge ends differ by (41, −13) and (9, −2) in map X/Z units. At the 40/39 join the
differences are (1, −3) and (3, −3). All four ends are at height 32.
The renderer preserves those small overlaps. The standalone playback test
approaches each join from the south and checks deck coverage across 281
columns at three times, including an interpolated view.

In the elevated free1 probe (set player Y to 0x00100000 at frame 4000,
take shots at 4012 and 4020), the original selection submits 54 primitives
of type 41 at snapshot 4010 and 21 of type 40 at 4018. With mapped scenery
enabled neither tag survives, and both views submit 48 placements.
Shadow traversal still occurs.

For a failing moving view, record camera poses and identify the surface by
map cell, type and position. Compare its presence, projected width, depth
winner and coverage at successive poses. A disappearing instance, a
coplanar overlap and a subpixel line require different fixes. The existing
stationary bridge test cannot distinguish them.

## Route to a standalone renderer

1. **Freeze the input.** Extend the existing [GameState](../src/native/game_state.hpp)
   reader at a simulation boundary before drawing. Include sector and
   origin, time, view mode and controls, camera subject and offsets,
   animation state, visibility conditions and palette inputs. Its current
   camera contains computed eye and matrix values. Use those as comparison
   data while deriving the view from simulation fields. Keep raw memory
   access in the adapter. The [historical prototype](state_renderer.md)
   documents useful transforms and a one-update timing mismatch.
2. **Build a separate executable first.** Link only portable snapshot and
   asset readers, scene construction and the graphics backend. Split model
   loading out of GlScene. Exclude Machine, Shadow, native dispatch,
   mesh emulation and game handlers from the link. Verify an initial
   sky, shoreline and camera replay without any running game. Fail visibly
   on unsupported inputs instead of filling gaps with the old picture.
3. **Decode assets as data.** Parse the model streams into geometry,
   instances, materials and explicit conditional parts. Report unsupported
   operations per type. Validate span endpoints, connected decks, road
   widths and material masks against multiple reference views. Deduplicate
   overlapping maps by instance identity. Use one world-space camera and
   depth convention for terrain, surfaces and structures.
4. **Complete the scene.** Add articulated parts,
   effects, ground detail and lighting. Reconstruct the palette from state.
   Give overlays a separate state-based interface. Verify a moving approach,
   a banked shoreline, an external camera, close crossings and stereo
   head turns using the same snapshots. Compare silhouettes, occlusion,
   temporal continuity and RAM independently.
5. **Switch only after independent playback passes.** Keep the shadow as
   a test oracle. A build that requires a single captured primitive, the
   original palette scanout or a fallback bitmap still fails the independence
   test, even if it matches every screenshot.
