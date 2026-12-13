# Can the flight renderer run from state alone?

**No.** As of e95436e, every successful flight picture in the new renderer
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

## Dependency inventory

| Stage | What the port implements | What still requires the game |
|---|---|---|
| Frame boundary | Interpolation and presentation scheduling | Live PC hooks at $4217c and $43306 capture a machine image and the final game camera. Flight eligibility also depends on the latest shadow snapshot. |
| Camera | Rotation interpolation, precision correction, widescreen, head tracking and stereo projection | Shadow view setup, camera placement, view effects and original row scales. A final view matrix from a previous game draw is already derived render state. |
| Sky, land and sea | Hemisphere, land background, decoded water meshes, clipping and shading | Shadow camera and backdrop flags, live palette. The shadow runs the old horizon and terrain routines for side effects before drawing the sun. |
| Selected static scenery | Map positions, deduplication, range test, world transforms, decal ordering and depth rendering | The offline model decoder executes translated polygon handlers. The shadow still traverses these models. A type tag suppresses their captured primitives. |
| Remaining scenery, moving models, effects, sun and ground dots | Some vertices are reconstructed at higher precision. GL expands strokes and triangulates polygons. | Game visibility, dispatch, draw streams, conditional geometry and primitive order. Correcting a captured vertex still requires that the original emitted it. |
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
The renderer selects 410 entries of 43 types. Exact deduplication leaves
404, then matching the offset type 33 span leaves 403 placements. Of these,
356 are buildings and towers. The remaining 102 raw entries cover 52 types.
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
| free1 | 4000 | 3998 | 45 | 177 | 151 | 26 | none × 26 |
| free1 | 4655 | 4653 | 47 | 226 | 161 | 65 | 44 × 34, none × 31 |
| free1 | 5200 | 5199 | 50 | 167 | 139 | 28 | none × 28 |
| free1 | 5715 | 5713 | 50 | 161 | 92 | 69 | 0 × 22, 14 × 28, none × 19 |
| mission7_combat | 4000 | 3999 | 45 | 72 | 52 | 20 | none × 20 |
| mission7_combat | 4655 | 4654 | 47 | 156 | 129 | 27 | none × 27 |
| mission7_combat | 5200 | 5200 | 50 | 417 | 317 | 100 | 14 × 61, none × 39 |
| mission7_combat | 5715 | 5715 | 45 | 202 | 140 | 62 | 44 × 34, none × 28 |

All eight submitted 1,393 water triangles separately. Every retained
primitive in this sample had a positive unit scale. A tag of `none` means
the normal model body could not be attributed at the current stack frame,
including distant handlers and non-model draws. Slot 0 is the player in
free flight. With `--original-scenery` all four free-flight capture totals
were identical and suppression fell to zero. This demonstrates that the
replacement step saves no original scene traversal.

## Roads, bridges and visibility

There is no general road layer in the renderer. Airfield pavement and
markings have explicit layers. Types 32 and 33 use independently placed
suspension spans. The other spans still depend on game selection.
The disk's nearest model dump gives 18 polygons and 132 lines per
suspension half. Types 36 through 41 yield **zero polygons** and respectively
15, 18, 12, 15, 27 and 72 lines. Drawing these lists as solid roads would
lose the deck. Full detail cannot reconstruct missing geometry.

In an elevated free1 probe (set player Y to 0x00100000 at frame 4000),
snapshot 4010 retained 54 primitives of type 41 and snapshot 4018 retained
21 of type 40. Both submitted 45 independent placements. These are
different views. The counts establish dependence on game selection, not
the cause of a particular flickering pixel. Haze changes contrast and
cannot stabilize selection, primitive coverage or depth ordering.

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
4. **Complete the scene.** Add moving records and articulated parts,
   effects, ground detail and lighting. Reconstruct the palette from state.
   Give overlays a separate state-based interface. Verify a moving approach,
   a banked shoreline, an external camera, close crossings and stereo
   head turns using the same snapshots. Compare silhouettes, occlusion,
   temporal continuity and RAM independently.
5. **Switch only after independent playback passes.** Keep the shadow as
   a test oracle. A build that requires a single captured primitive, the
   original palette scanout or a fallback bitmap still fails the independence
   test, even if it matches every screenshot.
