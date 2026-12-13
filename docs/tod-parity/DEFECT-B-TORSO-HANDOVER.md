# Defect B: zombie-suit torso hollow in the chapter 1 ending scene - handover (2026-12-07)

Status: FIXED (2026-12-07). Not a renderer problem: in the ending scene `World::Impl::Draw(0x2298, ...)` returned nullptr because
the model's slot was not loaded. The costume swaps the actor's kind (TypingOriginalCharacterKind), and EnemyInitPose loaded the swapped
kind's node models on demand (op 0x50) but not its skinned attachments (0x00555E58[kind]). The ending scene only loads the agent's files,
so pol file 146 (znsam2, which holds 0x2298) was released at frame ~9410 and the belly skin was skipped. EnemyInitPose now also requests
every attachment model of the swapped kind. The original's attachment draw 0x0048F0F0 also requires the slot to be loaded
(0x00A107AC[id * 0x10] bit 0x8000). Diagnosed with `TOD_SKIPLOG=1 TOD_SKIPCOUNT=1` (SKIPN model 8856 by fn 0x4842A0) and a request log.
In earlier sessions the "SCENE draw 0x2298" lines came from other scenes (intro, gameplay), where the file was resident.
The notes below are the investigation history.

## Symptom
Player picked up the zombie suit (costume A, flags word Tod 0xA372A0 / US 0xA39E40, bit 0x40). In the end-of-chapter-1 scene
("Let's meet at Sunset Bridge", also "James, go and prevent the confusion in the city") the costume actor (Actor25 task, node callback
0x485260, kind 7) shows backpack, straps and keyboard, but the torso below the ribs is missing: the chest ends in a hard straight edge
and the waist is a thin front strip; the shop behind is visible through the back/belly. The same actor looks right in the intro.

## Pose of that scene (from the running port)
Motion 886, tick ~50 (frame 25), game frame ~15046 in `--arcade 1` with `TOD_FORCE_ITEMFLAGS=0x40 TOD_AUTOTYPE=1 TOD_WARP=4`.
Other motions the kind-7 scene actor plays: 845 850 851 882 886 919 921 922 931.

## Model viewer (new, committed with this note)
`~/build/todi18n-new/src/port/model_viewer game --kind 7 --motion 886 --tick 50 --node 1=0x1CFB --yaw 90 --pitch 0`
(interactive: Left/Right rotate, Up/Down tilt, Home/End zoom, PageUp/PageDown tick, Space plays, Esc quits;
with `--screenshot out.png` it renders headless; `--list` prints every mesh with tex/isp/tsp/bounds/material sphere and the deformed
attachment bounds; `--no-skin`, `--hide NODE`, `--mesh-hide ID:MASK`, `--tex POL REF out.png` for textures). It composes a character
like World::Impl::AnimDraw: node models via game::EvaluatePose, optional node model swaps, and the skinned attachments of
tod::kSkinDefTable[kind] via game::SkinDeform.

Findings in the viewer, same pose:
* torso 0x1CFB alone (`--no-skin`): chest ends at the ribs, thin waist, **exactly the game's picture**.
* torso + attachment 0x2298 (default): the belly attachment fills the waist, solid body.
* attachment alone (`--hide 1`): chest + belly skin.
So 0x2298 (kind 7, base node 9, skin nodes 1,1,9,0; def via SkinDefsByModel) is what is missing in the game.

## What the game does with 0x2298
* It is submitted every frame (`ATTACH ... draw` / `SCENE draw 0x2298 skinCount 4`), fns 0x4842a0 / 0x482c70 / 0x484d40 / 0x441cb0 / 0x449020.
* SkinDeform runs and its output matches the viewer: game `x[-1.44,1.72] y[-0.09,1.71] z[-1.12,1.31]`, viewer `x[-1.62,1.62] y[-0.09,1.72] z[-1.10,1.12]`;
  node matrices plausible (skin nodes ~0.7-0.9 above the base).
* Hiding the attachment in the game (`TOD_HIDE_ATT`) changes nothing: it never shows. Hiding the whole torso node (`TOD_HIDE_NODE=1`)
  earlier showed a full chest (one run, not repeated systematically) - worth re-checking.

## Ruled out
* Pelvis node 9 skip list (Tod_e 0x475890 has the same HOTD2 ids; 0x22C6 not in it).
* Textures: no TEXMISSING for tod_etc2.bin refs 19..36; textures 35/36/22/24/25 are fully opaque (alpha 255).
* All 18 torso meshes opaque (tsp & 0x180000 == 0x80000).
* Backface culling (`TOD_CULL_OFF`), mesh sphere culling (no torso/attachment mesh culled with the item on screen; `TOD_NOMESHCULL` no effect),
  cull-flip (CullFlipModel only lists skies), alpha override, item culling, meshes 6/17 hidden, meshes 0/1 hidden.
* Material spheres of 0x1CFB are exact (farthest vertex == radius for every mesh).
* Warp speed / debug env vars: baseline at warps 4, 6, 8 all show it.

## Open lead (next session)
Why does ModelRenderer draw the dynamic skinned item in the viewer (SetScene, no gameView) but not in the game (DrawGame)?
Candidates: dynamic vertex buffer upload/offset handling (`dynVerts_`, `UploadDynamic`, `mesh.dynamic`, per-item `dynModels_`),
RenderPoseHistory::Apply (render_pose.cpp, temporal interpolation of dynamic geometry; it replaces item.model and sets cullable=false),
pass ordering/depth prepass (depth_shaders.h, `NeedsShadowCasters`), shadow-caster list. Try: print for the 0x2298 item in DrawGame its
batches (first/count, dynamic, culled, pass) and the dynVerts_ range, and disable temporal interpolation / depth prepass / shadows via
graphics options to see if it reappears. The original (Ghidra ghidra-tode, Tod_e) draws the attachments via 0x004EDAEC[kind][i] ->
0x00419E50 / Skin_DrawModel 0x00419B40; compare the draw state it uses.

## Debug hooks
Saved as a patch, NOT committed: `~/todi18n-torso-debug-hooks.patch` (apply with `git apply`): env vars TOD_ATTACHDBG(2,3),
TOD_HIDE_NODE, TOD_HIDE_MESH, TOD_HIDE_ATT, TOD_NOMESHCULL, TOD_DEBUG_CULL2/3/4, TOD_TEXDBG, ENDMOT motion log.
Recipe: `cd ~/projects/todi18n-new; Xephyr :58 -screen 800x600 -no-host-grab &; DISPLAY=:58 TOD_FORCE_ITEMFLAGS=0x40 TOD_CTL=/tmp/c58.sock
TOD_AUTOTYPE=1 TOD_WARP=4 ~/build/todi18n-new/src/port/tod game --arcade 1`, shots with `python3 tools/pi/ctl.py --sock /tmp/c58.sock shot out.png`
(the ending scene appears ~100 s in; match frames to a reference by downscaled difference). `ctl shot` is 1280x960.
Caution for tests: kill by explicit PID, never `rm` with globs, a run without autotype loses all lives.
