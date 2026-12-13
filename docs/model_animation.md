# Model animation in the original game

The fighter and carrier models contain executable polygon lists. The
68000 selects a subsequence by advancing A2, the list cursor. An op can
also construct vertices in the transformed pool at `$5d684`. Taking the
union of all faces or rotating the whole model loses these choices.

Addresses below use the patched LoadSeg image from `tools/loadseg.py`.
Op numbers are byte offsets in the jump table at `$33478`. See
[mesh format](mesh_format.md) for list termination and range words.
The matching C++ handlers are in `src/native/ops_body.inc`. S numbers
are one-based mesh dump labels. The active scenario record R is
`$5b47c + word($5acae)`, independent of the template number.

## Landing gear

G enters at `$2e96e`. When the grounded bit at `$5b47f` is clear,
`$2e980` toggles bit 7 of the player's R+124 byte (`$5b4f8`).
The update at `$3a784` moves bits 6..4 one step toward 6 with bit 7
set, or toward 0 with it clear. The low nibble has its own update at
`$3a742`. Read the stage as `(R[124] >> 4) & 7`. The direction can
change while the geometry is between endpoints.

| List operation | S5 mesh $49d54 | S4 mesh $4dcc0 | Effect |
|---|---|---|---|
| $d8 / $35118 | $49b78 | $4dab8 | At stage 6 or higher execute the following $c000 end op. Otherwise skip it. |
| $d0 / $3513a | $49b82 | $4dac2 | Derive pool points, then advance by 14 bytes per stage after the three operands. |
| $d4 / $351ac | $49b90…$49bd6 | $4dad0…$4db16 | Translate a shared shape to three selected positions and skip to the common drawing tail. |

The six visible blocks each project three vertices and run $d4.
In S5 their source offsets are $1ce through $228 in steps of $12.
The first triple is (0,−48,192), (39,−48,8), (−39,−48,8) in local
coordinates. The next is (0,−44,207), (37,−45,−1), (−37,−45,−1).
The nose and main gear follow different paths. The $d4 displacements
70, 56, 42, 28, 14 and 0 all land at $49bdc. Stage 0 shows fully
extended gear. Stage 6 draws none of this list.

## Afterburner

The throttle update in `src/native/engine.cpp` first sets $2000 in
the word at R+2 on reaching 120. A further increase at the limit sets
$0008. Reducing throttle clears it. Op $cc ($350cc) consumes a signed
word displacement and adds it to A2 only when **R+2 word bit 3** is set.

At $49958 in S5, the displacement is 24 bytes. The normal branch
draws two $0c polygons with colour words $0180 and $fd80. The lit
branch at $49974 uses the same vertex indices with $0189 and $fd89
and continues into $34 line work. The low colour nibble changes from
0 to 9. Another list at $49cf4 skips ten bytes between two terminating
$c4 operations with the same three offsets and colours $0180 / $0189.
S4 has the same selector at $4d8b4 and $4dbc2. Preserve each list's
branch and drawing order. A global palette swap would affect unrelated
surfaces and miss the extra primitives.

## Carrier radar

S9/S10 (Enterprise, mesh $4eb06) has op $110 at $4e514. Handler
$33682 adds `52 * (word($5abd2) & 15)` to A2. The first block starts
at $4e516. The clock is the game's frame counter, advanced conditionally
in `game_frame` ($2112c). Repeated presentations of the same game
state must select the same block.

All 16 blocks start with $7fff, a vertex count, a source offset and
$810c. For phase p the offset is `$258 + 30 * (p & 7)`. Each group
stores three face points and two opposite line endpoints. The fixed
pivot at pool offset $252 is (−1216,2080,−1536). The first face point
moves from (−1056,2112,−1536) at phase 0 to (−1216,2112,−1376)
at phase 4, a quarter turn around the vertical axis.

Phases 0–7 project four vertices. Phases 8–15 project five, reverse
the three inputs to the $10c facing test ($3369a) and use the other
line endpoint. For example phases 0 and 8 connect the pivot to $26a
and $270 respectively. The test can skip 18 bytes, changing the order
of the $08 line and $114 quad and which face colour ($fc0a or $fc08)
is used. A decoder needs both the phase and the view. S13 (ship mesh
$4f61e) has a second table at $4f126 with the same layout, starting
at vertex offset $168. Both tables were checked in the executable.
The similarly named animation op $118 reads a different record pool.

## Independent renderer

At startup `GlScene::load_scenery` requests an animated decode. The
mesh viewer still requests a single pose. In animated mode the decoder
follows the same polygon lists, recording the selectors reached on the
path to each primitive. A new selector queues replays with its other
possible values. Each replay starts from a private copy of the image
and emits only paths that consume all its nonzero fields. Conditions
reset at list boundaries. This lets independent lists share the body
geometry across poses. The cache keeps type identity and includes
the condition when merging primitives.

| Bits in the batch condition | Input |
|---|---|
| 0–3 | R+124 low nibble, values above 6 select the default branch |
| 4–6 | Gear stage, clamped to 6 |
| 7 | R+2 word bit 3 |
| 8–11 | Frame phase, shared by every instance |
| 12–14 | Hook stage from $5ab3f, 0–5 |
| 15 | Back side of the rotating assembly's local plane |
| 16–18 | Dispatch sequence, in countdown order from 5 or more through negative, plus S12's special zero state |

For the radar and tower the decoder evaluates both outcomes of
$32ad2. It saves the plane through the three inputs, scaling its
constant to local world units. The renderer transforms the eye into
the instance's frame and tests the plane there. It selects batches
before drawing, including for the separate eyes in VR. The simulated
clock and object fields come from the snapshot, independently of
pose interpolation. [Flight and scenery version 4](renderer_audit.md)
carry the state and conditional batches into offline playback.

Run `tests/check_model_animation.sh ORIGINAL.adf` for live state,
exported phase coverage and fixed-camera playback comparisons.
Re-export old assets to see animation. With `--original-scenery` the
shadow machine's original draw path remains available for comparison.

The independent path still uses nearest detail, walks both sides of
ordinary visibility trees and approximates facing outside the rotating
assemblies. It does not emulate all damage, explosion or small-record
effects. In particular $335f8 uses a different pool. The conditional
batches cover the selectors listed here, not arbitrary 68000 routines.

## Reproducing the state trace

Use the original ADF and an interpreter-capable build. Append these
lines to a temporary copy of `tests/data/cockpit_dynamic.txt`.

```text
3900 joy d
4050 joy -
4100 key 24
4160 key 59
4240 key 24
4350 key 58
4500 quit
```

```sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
FA18_REGS=3a742,5000,5acae:w,5b4f8:b,5b47e:w,5b4a7:b \
  build/fa18 --fast --native off --interpret --script "$script" \
  --frames 4510 "$adf" 2>&1 | grep '05acae:w=0000'
```

Observed player values at entry to the update, in hex, with decimal
script frames. The frame numbers describe this run only.

| Frames | R+124 byte | R+2 word | R+43 throttle |
|---|---|---|---|
| 3940 | 00 | 2000 | 78 |
| 4101–4125 | 80 90 a0 b0 c0 d0 e0 | 2000 | 78 |
| 4161 | e0 | 2008 | 78 |
| 4242–4267 | 60 50 40 30 20 10 00 | 2008 | 78 |
| 4350 | 00 | 0000 | 77 |

This replay verifies the aircraft state producers. The drawing paths
above come from the relocated model data and handler code. Pixel parity with
the original external view and a live carrier sweep remain unverified.

## What a general decoder can recover

There are two levels of dispatch. The [type table](mesh_format.md)
holds a 68000 function pointer alongside the model and list pointers.
Inside a list, op words select shared handlers. Models supply operands,
geometry and alternate sequences. Handler code defines operand lengths,
conditions, cursor arithmetic and generated vertices. There is no
universal frame count or duration field in these examples.

### Static placement with a moving part

Types 86 and 87 share draw entry $31c98, base $50d00 and near mesh
$50f72. At $50e3a op $124 ($33664) skips the following $c000 end
only for type 87. The continuation includes a distance gate ($01e0),
a line and op $120 at $50e50. Its handler $33674 uses the same clock
as the ship radar with a different stride, 18 bytes per phase.

All 16 entries starting at $50e52 project three vertices and invoke
$114. Phase 0 spans X from −212 to 212 at Z = 0. Phase 4 spans Z
from −212 to 212 at X = 0. Phases 0 and 8 use identical indices but
exchange front and back colours ($410c/$0003 versus $4103/$000c).
Caching by mesh address alone loses the type gate. Caching by vertex
positions alone loses the second half of the rotation.

### Code selecting whole lists

S3/S14 enter $36a26 before the polygon interpreter. The signed word
at R+76 selects the list written to both $5ad2e and $5ad32.

| R+76 | Negative | 0 | 1–2 | 3–4 | 5 or more |
|---|---|---|---|---|---|
| List address | $5184c | $51850 | $5183e | $51830 | $51810 |

S12's $36ac6 also tests the low nibble of R+124 at zero and sets
bit 0 there for positive R+76. These branches live outside the mesh.
Running a draw entry against live RAM merely to discover a variant
could change simulation state. Use the shadow copy for such calls.
