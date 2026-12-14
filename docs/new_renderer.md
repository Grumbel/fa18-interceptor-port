# New renderer (`--renderer new`)

OpenGL 2.1 / OpenGL ES 2 at the window's resolution and the display's frame
rate, widescreen, with the game itself unchanged (same RAM hashes as
`--renderer original`).  Code: `src/render/`, host side in `src/main.cpp`
(`present_new`).  Test: `tests/check_new_renderer.sh ORIGINAL.adf`.

The [renderer audit](renderer_audit.md) measures the remaining dependence
on original draw routines and defines a standalone playback test.

## Free camera

Press **End** in flight with `--renderer new` on a desktop display.
The simulation and audio pause. The camera starts at the latest flight
view with the horizon levelled. The cockpit and HUD disappear. The window
title reports X and Z in world-file units, altitude in metres and speed
in metres per second.

| Input | Action |
|---|---|
| Mouse or arrows | Look around |
| W / S | Fly forward / backward along the viewing direction |
| A / D | Strafe left / right |
| E / Q | Rise / descend vertically |
| Wheel | Adjust speed from 1 to 5,000 m/s (initially 100) |
| Hold Shift | Multiply speed by ten |
| Tab | Switch between the full view and independent scene |
| R | Reset position, orientation and speed |
| End or Esc | Return to flight and restore the previous mouse grab |

The full view rebuilds the scene on the shadow machine at the detached
eye. Object selection can still depend on the aircraft's sector, heading
and current flight view. For long trips, use **Tab** to inspect terrain
and mapped objects together with frozen scenario models, including your aircraft. This skips shadow traversal while moving and
uses the frozen flight palette and backdrop. The renderer still honours
startup options such as `--original-scenery`, which removes the independent
map placements and moving models. The camera passes through geometry and stops one metre
above sea level. VR keeps its existing headset controls.

Run `tests/check_free_camera.sh ORIGINAL.adf [fa18]` with Xvfb and xdotool
to exercise the shortcut, movement, layer switch, reset and return,
then compare RAM histories with an uninterrupted flight.

## Where the scene comes from

    ./build/fa18 --renderer new --haze ORIGINAL.adf
    ./build/fa18 --vr --haze --buildings examples/skyline.buildings ORIGINAL.adf

| Scene element | Selection and geometry | Drawing |
|---|---|---|
| Buildings, towers, hills and three bridges | World maps and decoded static meshes | Independent GL depth pass, optional haze |
| Runway pavement and markings | World maps and decoded flat meshes | Ordered GL passes with depth testing and optional haze |
| Added placements | Text file, boxes or decoded meshes | Same depth pass |
| Sky, sea and land backdrop | Camera and decoded water tiles | GL stencil and palette |
| Sun | Fixed world direction from `$43306` | Angular shading on the sky hemisphere |
| Ground patches and road lines | Distant map meshes in world units | Ordered GL passes before the airfields |
| Scenario models | Live slots matched to offline template meshes | Independent GL depth pass |
| Ground dots and triangles | Repeating ground pattern from the disk | Plane-2 stencil operations |
| Cockpit views of the player aircraft, unmatched models and effects | Game state and original drawing routines on the shadow machine | Captured primitives in painter order |
| HUD and instrument panel | Original 2D routines on the shadow machine | Textures, split by depth in VR |

### Sun

Each eye samples the sky along its own viewing rays. The sun has an
angular radius of about 2.6 degrees, matching eight rows at the original
forward focal length. Its centre brightens toward white and the gold
glow fades with angular distance. Stencil bit 5 marks sky samples so
foreground geometry occludes the glow. A flat eye image stretches near
the edges under perspective projection. The solid angle remains constant
as the head turns, measured by `tests/check_flight_view.sh`.

The view starts to brighten 22 degrees from the sun and reaches full
white within one degree of its centre, including the cockpit and HUD.
Use **Graphics > Sun whiteout** in the debug menu to disable the wash
while keeping the sun and its halo. Both VR eyes use the head
direction so their brightness matches. Turning away restores the view
immediately. Debug overlays remain readable.

### Cockpit lighting

**Graphics > Cockpit lighting** switches between the original palette
and a sunlit panel. The new renderer transforms the sun into seat axes
before applying any headset rotation. Both eyes see the same lighting.
The panel's rounded upper corners are painted in its dark border
colour below the original's 3D view; that colour, flood-filled from the
two top corners up to the rim, is left transparent so the scene shows
there.

The grey nose artwork (with its tip, `$47f02`) and panel paint receive warm direct light and
cool ambient light. The HUD, coloured displays and warning lights keep
their original colours.

The panel is flat artwork. `render/cockpit_light.hpp` approximates a
sloping instrument face, side sills and a projecting lip to cast soft
shadows as the aircraft turns or rolls. These shadows are local to the
front panel. The VR cockpit shell and outside scenery cast no shadows
onto it.

### Ground detail

The near-ground marks come from the original distance table at
`$3c510`, three placement lists at `$3c910` and six triangle shapes
at `$3cebc`. The renderer selects a grid origin every 2048 map units
and switches lists at heights 128 and 224. A close triangle becomes
a point beyond the first distance band or above height 512. The
height ceiling depends on the interactive detail setting. Standalone
playback uses the 2048-unit ceiling.

Ground marks use the same camera and eye positions as the terrain.
Their stencil operations clear plane 2 for points and copy plane 3
into plane 2 for triangles. This gives different colours over land
and water. `--original-scenery` restores the captured ground marks.

### Moving objects

The renderer samples the 16 scenario slots at view setup. For each active
slot it matches the model and detail list addresses to the mission
templates. It uses absolute positions and rotates local mesh vertices
by the interpolated aircraft axes. A slot change or a large position
jump breaks interpolation. The original slot draw is suppressed only
when the renderer has a matching mesh. The player model appears in
external views and the free camera. Cockpit views retain the original
view-dependent parts of the aircraft.

The offline decoder identifies polygons generated by $33936. New
scenery exports store them separately as ground shadows. The renderer
projects their local X/Z footprint onto the sea-level plane and applies
the model's altitude cutoff. Elevated decks and the original visibility
gates are still approximations. Re-export older scenery to separate
these polygons from the aircraft.

The nearest detail level retains conditional drawing batches. The
decoder replays the original polygon handlers on private memory at
load time. At presentation, each instance selects its own gear stage,
exhaust, damage and deployment state. Rotating assemblies on ships
and tower type 87 use the game clock and the eye position. See
[model animation](model_animation.md) for the original selectors,
remaining limits and a reproducible state trace. Use
`--original-scenery` for the game's own selection and drawing.

Both Enterprise templates have paint on the flight deck and a “65” on
each side of the island. At load time the renderer groups each base
surface with its coplanar paint. They draw in list order with depth
testing against the rest of the scene. Only the base writes depth,
after the paint is complete. This keeps widened strokes from intersecting
their own wall at oblique angles. Paint appears only on the upper deck
and the outward faces of the walls, identified by triangle winding.
`tests/check_model_animation.sh` checks both templates, opposite island
walls and two approach views one world unit apart.

### Mapped scenery

The [map format](world_format.md) gives absolute positions. The original
selection step runs scripts based on cell and heading and limits output
lists to 70 entries. Widening the projection only helps objects that
reach the draw stage. In particular a headset can look behind the pilot
while the script still selects objects ahead.

At startup the new renderer reads all three maps after any `--world`
edits. The reference disk has 512 entries across 95 types. After
deduplication, 496 placements use the independent renderer.

| Placements | Types | Geometry |
|---:|---|---|
| 356 | 45–48, 73–74, 86–87, 91–92 | Buildings and towers |
| 40 | 27–31, 43–44, 50, 52–69, 77–81 | Airfield pavement and paint |
| 48 | 20–21, 23–26, 82–85 | Ground patches |
| 26 | 89–90, 93–116 | Road lines and surfaces |
| 7 | 49, 51, 71–72, 75–76, 117 | Other structures, lines and ramp |
| 6 | 42, 70, 88 | Hills |
| 2 | 32, 33 | Suspension bridge halves |
| 8 | 34–38 | Four suspension sections, two truss sections and two approaches |
| 3 | 39–41 | Low bridge with sloping approaches |

The offline decoder walks both sides of visibility tests. The renderer
keeps the first copy of each identical opaque structure primitive,
then combines consecutive draws with the same primitive mode and pen.
The ten bridge models together take 50 batches for a single instance
of each, down from 957. Coplanar pavement and paint retain every
primitive in the original order.

These counts describe map entries. They say little about how much of
the picture the renderer owns. For example, the same small buildings
repeat widely. The renderer uses the nearest
decoded detail level, a horizontal 20 km range and GL clipping for the
actual window or eye. The shadow still executes their handlers. The
renderer drops their tagged primitives before both painter and depth
passes to avoid duplicate surfaces.

Use `--original-scenery` to restore game selection and drawing for all
these maps, or `--original-buildings` for buildings and towers alone.
The game selects all mapped objects with `--native off`, which lacks
the native object observer, or if world decoding fails. Explicit
`--buildings` placements remain independent and require a 24-bit depth
buffer, as does independently drawn map scenery.

The pavement models (30, 56, 57, 79) set bit 3 on land pen 4 to get
pen 12. Markings toggle bit 1 to get pen 14. The renderer uses these
resulting indices directly, including at intersections, and preserves
explicit pens on line details. It tests pavement then paint against
the captured scene depth without writing depth. Thus coplanar markings
remain visible regardless of placement file order. Raised geometry
then writes depth normally. This assumes a runway on land at sea level.

The two maps of the suspension bridge disagree on the type 33 origin
by 64 map units. The renderer prefers the near entry when matching
the same section within that tolerance. All bridge decks now come
from the nearest detail level. The [renderer audit](renderer_audit.md#roads-bridges-and-visibility)
describes the recovered surfaces and the checks at the joins.
For a close view of both halves in free flight 1, use

    ./build/fa18 --renderer new --haze --buildings examples/bridge.buildings ORIGINAL.adf

`--haze` adds aerial perspective by blending scenery and ground toward
a light blue (#84b4f0). The blend weight is 0.20 × (1 − exp(−distance
in km / 8)), about 4% at 2 km and 14% at 10 km. Even at the horizon
surfaces retain 80% of their original colour, keeping land and sea
distinct. The sky uses the same 20% tint at the horizon, fading smoothly
to its original colour about 37 degrees above it. The gradient follows
the horizon through turns and head movement. The cockpit and HUD keep
their original colours.
The option also works with `--original-scenery` and requires 24 depth bits.

Independent scenery writes tinted RGB and sets stencil bit 4. After the
palette resolve, the renderer replays captured geometry at equal depth,
undoing the projection scales to measure distance. Each covered sample
gets a single layer of haze and sets the same bit. The reflected sky
hemisphere shares its horizon edge with the sky. Each downward ray
intersects sea level at a distance given by eye height divided by the
vertical component of the unit ray. This removes the uncovered strip
beyond the old 100 km quad. A stationary 4×4 ordered dither reduces
colour banding in the 8-bit output. Geometry without
a known scale can inherit the haze of the surface behind it.

Run `tests/check_mapped_scenery.sh ORIGINAL.adf` for the widescreen edge,
distance tint, bridge and hill placement, and both eyes when looking 120 degrees left. The test
compares edited map and explicit placements over eight frames.

## Why the remaining scene uses the game code

The earlier attempt (`state_scene`, removed) drew decoded models with a
depth buffer.  That cannot be faithful:

- A model's draw stream (`$32666`) is a decision tree of plane nodes; each
  leaf is the back-to-front order of polygon lists for that viewing region.
  Only one side of a node is followed.
- A polygon list is abandoned at a back-facing polygon without a back
  colour (deck markings follow their deck); polygons have back colours.
- About 70 op handlers are in use, many reading run-time state (frame
  counter, altitude, scenario record, view matrix).
- Much is drawn outside the object pass `$2fc14`: the sun (`$43306`, a
  disc), the ground dots (`$3c1bc`), the effect slots (`$272e4`), and two
  ground-layer passes over the object list (`$2fa6c`, `$2fa7e`; named
  `start_text_stream_*` in flow.cpp, which is wrong).

The shadow machine preserves these decisions for the remaining objects.

## Shadow machine (`shadow.{hpp,cpp}`)

A second `amiga::Machine`, booted from the same disk, no recompiled code,
no emulated time.  Per game frame the game's RAM and registers are copied
at the entry of `$4217c` (`Machine::capture_image`, about 0.8 MB) and the
camera is read at `$43306`.  `Shadow::build(alpha, widen, frame)` then, for
every presented picture:

1. restores the newest image and writes the moving state of a moment
   between the previous (alpha 0) and the newest (alpha 1) frame into it:
   scenario records (position +20/24/28 with sector +6/+8, angles
   +102..106, matrices +128/+146), small records, effect slots;
2. runs `$4217c`, then replaces `$5aed0` by the exact, interpolated camera
   rotation (float versions of `$42bbe` / `$42b6e`, slerp), row-scaled and
   rounded like the original's; row 0 is divided by `widen` so the
   matrix-based culling covers a wide picture within the selected lists;
3. runs `$2f4a6` and replaces the camera position (`$5ad5a..`, `$5ad6a..`,
   `$5ad70`, `$5ad74..`) by the interpolated one;
4. runs `$39a54`, `$2f7b8`, `$39b06`, `$39dd0`, `$42f48`, `$3f284` (the
   last two only for the plane masks they leave), then with capture on
   `$43306`, `$2fa6c`, `$2fa7e`, `$3c1bc`, `$272e4` / `$2fc14` as in
   `game_frame`;
5. runs the cockpit / HUD block of `game_frame` twice with the real
   drawing routines, on a view area of all zeros and of all ones: pixels
   that come out equal were drawn (overlay), the others belong to the 3D
   view.

Capture: PC hooks at `$38c0c` (polygon), `$43a56` / `$4397c` (line),
`$4389c..$438b4` + the plot leaves (point, disc), `$44b50` (2D fill).
During 4 the leaves are stubbed (`Machine::add_stub`): `$44b50`, `$44686`,
`$441fc`, `$44212`, `$44276`, `$43dcc`.  `$38c0c` itself runs: its result
steers the model code.  Plots made inside the fill and line routines
(`$44dfe`: polygons of one or two pixels become dots or lines) are not
primitives; the renderer applies the same minimum size.

Precision: `$5aed0` has about 8 bits, so `Frame::refine` (exact matrix x
inverse of the quantised one) takes the captured view-space words to the
exact camera.  A captured vertex that is the transform of a vertex of the
model being drawn (`glr::set_object_observer`, pool `$5d684`, checked
against the captured words) is replaced by its unrounded transform; see
`Capture::snap`.  With `--original-scenery`, ground dots (`$3c1bc`) are transformed by their own
code from a camera position in whole world units and plotted at whole
pixels; they are captured before that (`Capture::ground_vertex`, hooks at
`$3c390` and `$3c452`) and transformed again without rounding, with the
fraction of the camera position (`$5ad5a`).

Runway markings and extrusions can be constructed after the vertex pool
is transformed. At startup the renderer caches the mesh viewer's decoded
static primitives by mesh header and draw stream. For each captured line
or polygon, `Capture::static_shape` projects candidates with the same
vertex count and order. The closest match must agree within five view
units on every component. This allows for rounding accumulated by the
original span and extrusion operations. The matched vertices use
fractional model scale and translation, then the same camera correction
as the rest of the scene. The original still chooses visibility, detail,
plane operations and drawing order. Unmatched shapes fall back to the
vertex pool and finally to the captured words.

Set `FA18_POOL_ONLY=1` for the previous vertex-pool correction alone.
`tests/check_runway_motion.sh ORIGINAL.adf` measures excess sideways
travel of the centre stripe over 20 pictures of a straight runway roll
and compares RAM histories. It omits the pitch input at frame 4400 so
the camera stays level during the measurement.

`FA18_SHADOW_VERIFY=1 fa18 --renderer original ...` compares the shadow at
alpha 1 with what the game drew in the same frame (`FA18_SHADOW_DUMP=1`
lists mismatches).  Under 1% of frames differ, at view changes (one-shot
flags consumed before `$4217c`).

## Renderer (`gl_scene.{hpp,cpp}`)

- The captured painter pass has depth testing disabled and constant clip z. No near
  or far plane, nothing disappears close up.
- The stencil buffer holds the palette index (bit n = bitplane n).  A
  plane operation is stencil REPLACE under a write mask, an inversion
  INVERT, the plane copy of `$45014` two masked passes.  Sixteen passes
  resolve the indices through the palette of the game's screen (row 20 of
  the scan-out).  With a multisampled window this is antialiased.
- Ground: stencil cleared to the backdrop (4 land, 6 open sea), the water
  polygons of `terrain.hpp` at sea level (plane 1), the sky as the upper
  hemisphere of directions (w = 0; plane 0).
- Projection: columns `159 - 160 x/z`, rows `89 - 90 y/z` (points one row
  lower) of 320x200, i.e. clip `x = -x/z - 1/(320 widen)`,
  `y = 0.105 + 0.9 y/z`.
- Lines: 0.6 low-res pixels wide, at least 1.25 output pixels.
- Overlay (cockpit, HUD, messages) and non-flight screens: textures with
  sharp enlarged pixels, per-row palette of the game's screen.

## Presentation

`present_new` draws once per emulated frame and then, until the next one
is due, further pictures of the moments in between: with vsync as many as
fit (the swap paces the loop), without vsync evenly spaced, `--render-fps`
or the display's rate per second (measured offscreen: 120 and 240 of 240).  The picture lags one game
frame, so every moment shown lies between two frames the game computed.
`FA18_PRESENT_DEBUG=1` reports pictures per second and the time per
picture; `FA18_SHADOW_PROFILE=N` the shadow's stages.

Environment switches: `FA18_NO_INTERPOLATION`, `FA18_SHADOW_ALPHA=x`
(tests), `FA18_NO_SNAP`, `FA18_MSAA=n`, `FA18_NO_VSYNC`, `FA18_NEW_4X3`.

## Open

- Pause and everything outside the 3D view is the game's 320x200 screen.
- The front panel and HUD retain the original pixel resolution. Cockpit
  lighting changes the panel colours after each redraw.
- Unmatched derived vertices, shadows and effects can still move in fixed-point steps.
- `$42f48` / `$3f284` run on the shadow only for their plane masks; about
  a third of the shadow's time.
- Not yet tried on a real display by the author: vsync pacing at 120/144
  Hz, GLES 2 devices, the web build (single canvas).
- VR: `--vr` (docs/vr.md) follows the head and draws the scene in stereo
  (each primitive carries its unit, `Prim::unit`); the HUD's symbols are
  at infinity, the rest of the cockpit a flat picture 0.7 m ahead
  (`Frame::overlay_part`), surrounded by the VR cockpit shell.

## Adding buildings

    ./build/fa18 --renderer new --haze --buildings examples/bay-area.buildings ORIGINAL.adf

The Bay Area example adds 2,111 boxes in 21 districts. Look for low
airport hotels and offices on the left in Free Flight 1, then fly north
along the peninsula toward the San Francisco skyline. Oakland has a
smaller downtown cluster across the bay. The street grids and heights
are fictional, fitted to the game’s coastline. Each box can stand in
for a whole block. District comments in the file mark groups you can
edit or remove.

### Small airfield example

    ./build/fa18 --renderer new --buildings examples/airfield.buildings ORIGINAL.adf
    ./build/fa18 --vr --buildings examples/airfield.buildings ORIGINAL.adf

The example adds two hangars and a stepped tower to the right of the
starting runway in free flight 1. Each line describes one rectangular
building at sea level. Blank lines and comments starting with # are fine.

    X Z  width length height  yaw  end side roof

- X and Z locate the footprint centre in [world file](world_format.md)
  units, 256 internal units each, in [0, 2097152). For cell (cx, cz)
  and local offsets (u, v), use X = 16384 cx + u and Z = 16384 cz + v.
- Dimensions are metres, positive and at most 10000. At zero yaw,
  width runs along X and length along Z. Positive yaw rotates +X
  toward +Z in degrees (-360 to 360).
- The last three integers select live palette entries 0 through 15
  for the two ends facing ±Z before rotation, the sides and the roof.
  Avoid coincident surfaces, where equal depths tie.
- Buildings are visual only. They consume no object slots and have no
  collision or mission logic. They can coexist with an edited --world.
  The renderer skips centres beyond 20 km horizontally.

### Combining painter order and depth

The original stencil pass runs unchanged. Before resolving the palette,
a depth-only pass replays captured geometry with known units.
Multiplying each eye-relative vertex by Prim::unit puts all objects on
one scale without changing x/w or y/w. The window projection includes
camera.scale[2] in w. The eye projection already cancels this factor.
Both use clip z = w - 2 near, with near corresponding to 0.5 m and
no far plane. This option requires 24 depth bits.

The new geometry starts in world coordinates. Subtract the camera and
rotated eye offset before converting to float, then apply the same
world-to-view matrix as water. Opaque structures write depth and
replace all four palette bits or write haze-adjusted RGB. The normal palette and cockpit passes
follow. This preserves drawing tricks between original primitives.

The painter pass expands strokes in screen space at unit depth. To
recover their depth, multiply each expanded corner by its endpoint's
view Z and the primitive unit. Points and discs use the centre depth.
The original control tower cab uses lines for its supports. A far wall
shows through the gaps between them while a near wall hides them.

Depth reconstruction still treats partial plane operations as opaque
and excludes primitives without a known scale.
The shadow machine still runs the original object selection and BSP
traversal. With native routines enabled it forces the nearest model
detail bands, including within polygon lists. The water mesh includes
all altitude bands. These choices leave the live simulation alone.
Shadow verification follows the live detail setting and `--native off`
retains the original model LOD. Game-selected objects can still appear
or disappear at visibility boundaries. See [mesh format](mesh_format.md) for the model streams.

Run tests/check_buildings.sh ORIGINAL.adf to check file order, RAM hashes
and visibility of the original tower shaft against near and far walls.

### Placing models from the disk

    ./build/fa18 --renderer new --buildings examples/skyline.buildings ORIGINAL.adf

A placement file can mix boxes with records of the following form.

    model TYPE X Z yaw

TYPE is a static object table index (17–117), as printed under
`type` by `--mesh-dump`. X and Z locate the model origin. Yaw uses
the box convention above. The example uses types 73, 74 and 86.
Only placements go in the file. The mesh viewer decoder reads the
models from the supplied game executable at startup.

The renderer caches the first decoded detail level per requested type.
It triangulates polygons in object space and draws their triangles,
lines and points double-sided with depth testing. Mesh lines use the
same screen-space width as captured lines, 60% of a projected Amiga
row with a 1.25 pixel minimum. The renderer clips each line at the
near plane and expands it into two triangles per eye, preserving the
depth at each end. Points remain one GL pixel wide.
Outside the runway cases above, masked and XOR
operations depend on prior drawing and are omitted. Distant ground patches use a different transform and
are rejected, as are types with no usable geometry. The viewer explores
multiple drawing branches, so animated parts and coplanar details can
differ from the game's current view.

For a regular model, let s be the low nibble of mesh byte 6 and d
the dispatch shift at `$5adb0`. In `render_body` the shifts at
`-6(a6)` and `-8(a6)` sum to s + d across all three distance bands.
The dispatch shift cancels when converting the transformed vertices
back to world units. The resulting scale is 256 / 2^s internal units
per decoded coordinate. Type 73 has s = 1 and a height of 800, giving
152.4 m. The building test compares this tower against a box with
independently specified metric dimensions, excluding its flat shadow.
