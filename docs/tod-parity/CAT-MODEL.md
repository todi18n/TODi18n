# The cat (skeleton kind 26, actor 0x53)

Found 2026-12-23 while looking for models in the game data. The cat is a small rigid-segment animal in `Tod_e.exe`'s
data; the port has no code of its own for it beyond the generic actor 0x53.

## Files

| What | Where |
|---|---|
| Models | `pol/cat.bin`, 18 models, ids `0x917`..`0x928` (2327..2344). Pol file 165 in Tod_e (159 in HOTD2, same 18 models) |
| Textures | `tex/cat.bin`: ref 1 = 64x128 (the head, half a face), ref 2 = 64x64 (the head's second mesh, not visible from the front) |
| Motions | `mot/nya.bin` ("nya" = meow), mot file 35, 12 motions, ids 803..814 |
| Skeleton | kind 26 (0x1A), 19 nodes, table `0x4FE298` (see `LoadSkeleton`, `src/game/anim.cpp`) |

`0x3B98` also maps to pol file 165 in the model-to-pol table (`0x509370`); it is not one of the cat's 18 models.

## Skeleton (kind 26)

Rigid parts, no skinning. Node 0 has no model; it holds two chains (front body `node1`, back body `node9`).
Offsets are the node's translation from its parent (x forward). The part names are read off the part renders
(`model_viewer game --model 0x91d` etc.) and the offsets; they are not from the original's data.

| Node | Model | Parent | Offset (x, y, z) | Part |
|---|---|---|---|---|
| 1 | 0x923 | 0 | 0, 0, 0 | front body / chest |
| 2 | 0x91D | 1 | 1.992, 0, 0 | head (two meshes: mesh 0 = face with tex 1, mesh 1 = tex 2) |
| 3 | 0x91E | 1 | 1.082, -0.421, -0.385 | front leg, upper (z < 0 side) |
| 4 | 0x927 | 3 | 1.288, 0, 0 | front leg, lower |
| 5 | 0x917 | 4 | 0.780, 0, 0 | front paw |
| 6 | 0x91F | 1 | 1.082, -0.421, 0.385 | front leg, upper (z > 0 side) |
| 7 | 0x928 | 6 | 1.288, 0, 0 | front leg, lower |
| 8 | 0x918 | 7 | 0.780, 0, 0 | front paw |
| 9 | 0x920 | 0 | 0, 0, 0 | back body / hips |
| 10 | 0x921 | 9 | 1.263, 0.341, -0.321 | hind leg, upper (z < 0 side) |
| 11 | 0x91B | 10 | 1.456, 0, 0 | hind leg, lower |
| 12 | 0x919 | 11 | 0.725, 0, 0 | hind paw |
| 13 | 0x922 | 9 | 1.263, 0.341, 0.321 | hind leg, upper (z > 0 side) |
| 14 | 0x91C | 13 | 1.456, 0, 0 | hind leg, lower |
| 15 | 0x91A | 14 | 0.725, 0, 0 | hind paw |
| 16 | 0x924 | 9 | 1.979, -0.026, 0 | tail, base |
| 17 | 0x925 | 16 | 0.766, 0, 0 | tail, middle |
| 18 | 0x926 | 17 | 0.859, 0, 0 | tail, tip |

## Motions (`nya.bin`)

Ticks from the motion tick table (`0x4FE640`, one s16 per motion id). Descriptions are from stills at a few ticks
(sheet rendered with `model_viewer`, 2026-12-23) plus a run through every motion in the viewer; they are approximate.

| Id | Ticks | What it looks like | Used by actor 0x53 row |
|---|---|---|---|
| 803 | 48 | walk | 0, 1, 2 |
| 804 | 48 | walk, slightly different stride | none |
| 805 | 79 | prowl (low, stretched) | 1, 2, 4, 5 |
| 806 | 44 | crouch | 1, 2, 3, 5 |
| 807 | 49 | walk, tail curled at the tip | none |
| 808 | 58 | lying down | 0 |
| 809 | 49 | lying, tail moving | 0 |
| 810 | 99 | sitting (the longest) | 2 |
| 811 | 49 | walk, tail flicking | none |
| 812 | 58 | sitting | 3 |
| 813 | 49 | crouched walk | 2, 3 |
| 814 | 58 | standing, tail up | 5 |

## Actor 0x53 (the cat's only known user)

`TaskActor53` (`src/game/world_st2_actors.cpp`, original `0x00431250` -> `0x00431340`): a background figure with
skeleton 0x1A. Spawn-record byte P s16 0 selects a row of the table at `0x593B80` (5 s16 per row, motion ids, `-1`
ends the row); `0x593BBC` holds the loop count per entry (`-2` loops forever). Removed after 1000 frames. P s16 1
== 1 selects alternative models; >= 2 exists in game type 1 only (the actor destroys itself there).

| Row | Motions (loops) |
|---|---|
| 0 | 808 (forever), 809 (1), 803 (forever) |
| 1 | 803 (4), 805 (1), 806 (forever) |
| 2 | 810 (2), 813 (1), 803 (1), 805 (1), 806 (forever) |
| 3 | 812 (4), 813 (1), 806 (forever) |
| 4 | 805 (forever) |
| 5 | 814 (2), 805 (1), 806 (forever) |

Not found yet: which stage and scene spawn actor 0x53, so whether the cat is seen in normal play is unconfirmed.
Motions 804, 807 and 811 are in `nya.bin` but in no row of this table.

## Viewing it

```
model_viewer game --kind 26 --motion 803 --yaw 90 --pitch 5        # side view, Space plays, PageUp/Down step ticks
model_viewer game --model 0x91d                                    # one part
model_viewer game --tex cat.bin 1 head.png                         # the head texture (left: rgb, right: alpha)
```

## Gotcha: the head texture is half a face

Texture ref 1 holds only one half of the face. The head mesh (`0x91D` mesh 0, TSP `0x200C245C`) covers the right
half with u in 0..0.86 and the left half with u in 1.14..2.0; TSP bit 18 (flip U) makes the hardware mirror the
texture at u > 1, so both halves match. A renderer that wraps instead of mirroring draws a black wedge down the left
half of the face and a stretched eye. The game's draw path (`DrawGame`) honours the bits (`kAddr` in
`model_renderer.cpp`); the viewer's reference draw (`Draw`, `DrawWithMatrix`) used a fixed wrap state until
2026-12-23 and now uses each mesh's own U/V modes.

## Using it as a model-replacement example

The cat shows the shape a replacement has to take: one model id per node, parts modelled around the node's pivot,
animations stay in `nya.bin`. See the tutorial zombies (kinds 7, 11, 14, 16) for the same layout with 15 nodes.

## Use in the port: the tutorial's Final Test (lesson 2), branch `cat-final-test` only

`main` keeps the original's zombies in the Final Test. The branch `cat-final-test` (first commit `007e7c7`, reverted on `main` in `c25d619`) lets the
cat fall in instead (`FinalTest` in `src/game/world_tutorial.cpp`; the port's own change, not the original's behaviour). Kind 26 for every key class, motions from `nya.bin`: 814 while falling, 806 (crouch) after the
landing, 808 (lying down) when the letter is typed; the cat sinks into the floor like the zombie corpse did, without a blood pool. The
cat faces the camera at yaw 0 (its profile is at +-0x4000), scale 4 (`anim.scale`), the letter tile hangs 3.4 x scale above its feet.
`nya.bin` and the cat's pol file load on demand. Test hooks: `TOD_TUT_ZOMBIES=1` brings the zombies back, `TOD_TUT_CATSCALE`,
`TOD_TUT_CATYAW`, `TOD_TUT_CATTILE` tune the look. Quick view: `TOD_TUT_AUTO=1 TOD_TUT_VARIANT=2 TOD_TUT_JUMP=0x9792B4 tod game --typing
--tod-front --tutorial 2 --screenshot out-%d.png --frame 1420 --every 12 --every-from 1324` (from the repo root).
