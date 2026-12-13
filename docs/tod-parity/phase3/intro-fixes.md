# Story intro fixes (p3v-intro)

Intro = Tod VM modes 13 (adv2, ~4900 ticks) then 12 (adv, ~3700 ticks), see `title-intro-ids.md`. Test rig: `~/todi18n-inv/p3v/intro.py` (shots every N frames), `TOD_NOTE_FRAMES=1` shows unported actors.

## 1. Date caption "2000. 2. 26" on the clouds (actor 0x50 not ported)

Port log: `note at frame 4932: actor type 80 not ported: placeholder task`. Script (advevtbl scene 0, 0x977464..): load_tex 0x16C, `spawn0c 0x97A1B0` at tick 2 of mode 12; the record is type 0x50, pos (320, 240), state 0x78, params[0] = kind 0x10.
Tod_e `0x4AA5E0` (actor 0x50 ctor): kind 0xC..0xF -> sprite base 0x2D/0x31/0x35/0x39, update `0x4AA6A0`; kind 0x10 -> base 0x29, update `0x4AA890` (date caption). The update spawns sprite effects through `0x4AAA80` (task `0x4AAB00`, drawn by `0x4AAD10` -> `0x4930B0`, depth 1.0, flags 0xA centre) at counters 0, 0x78, 0x7D, 0x82, 0x87, 0x8C, 0x91 and dies after 0xA0. It is the same effect task as the game-over letters (`0x499C60`/`0x499CE0` in Hod2), so the port's `SpawnSpriteFx` is reused; in the typing reference it now draws through `TodSprite` (Tod raw sprite ids) instead of the dead HUD effect list.
Fix: `NameCard` actor in `world_modes_story.cpp`, `TaskSpriteFx` draws Tod sprites. The same actor (kinds 0xC..0xF) produces the name cards ("James", "Gary", ...) spawned by op 0x0C later in the intro (records 0x97960C, 0x979910, 0x97A184, 0x97A100, 0x979DC8, 0x97A158).
Verified: shots 4940..5120 show "2000. 2. 26" fading in, glowing, pulsing out (`~/todi18n-inv/p3v`).

## 2. Boat of the agents missing (stale Hod2 model ids in the actor-0x25 extra draw)

The agents of the boat scene (adv scene 0, tick 7174..7325, section 0xF) are four type-0x25 NPC records (0x979C18.., kinds 0x39..0x3C); the third (0x979CF0) has P s16 6 = 3 = "extra draw 3". `World::Impl::Actor25Extra` (`world_st3.cpp`) drew the Hod2 ids `0x1A37` (boat), `0x24A + n` (bow waves), `0x10DF` (extra 4), which are other models / nothing in Tod, so the people sat in the air on the water. `TOD_DRAWDUMP=7250` showed no boat model at all; the script loads `0x1AEB` at tick 6651 and unloads it at 7325 (`load_model 1AEB` @0x978... / `unload_model 1AEB` @0x9783C8) and nothing drew it.
Tod_e `0x47A150` (actor 0x25 draw, jump table `0x47A3B0`): case 1 `push 0x1AEB` at 0x47A1D4 (translate (-1367, -17, -1843)), case 2 at 0x47A203 (rot 0xAAAA), case 3 `push 0x1AEB` at 0x47A261 on the path `[actor+0x1360]` at tick `0xA10210`, bow waves `add edx,0x279` (`counter 0xA0D228 % 22`) at 0x47A2FE and 0x47A33D, case 4 `push 0x111C` at 0x47A386 when the camera id `0xA0D1F8` is 0xA3. A byte search of the whole `.text` finds no `0x1A37` / `0x24A` / `0x10DF` immediate.
Fix: boat 0x1AEB, waves 0x279 + n, extra 4 model 0x111C. Verified: shots 7190..7290 show the white speed boat with red stripe, windscreen, bow waves, the four agents inside. The same function serves arcade stage 3 (NPC boat, extras 1..4); not re-run there.

## 3. Boss implosion: background black instead of the red dome (sky model 0x1853 not flipped)

Adv2 (mode 13) scene at tick 3312..3803 (`next_variant 1B`, `set_2c34 3` = sky type 3, spawn 0x978134 = the kind-0x55 boss). Sky table `0x5B4220[3]` = models 0x1853 (etc_1.bin) + 0x1E45. `Sky::Update` draws a dome with scale (1.2, 1.2, -1.2) (Tod_e task 0x4132D0), whose negative z turns the winding; `Res_LoadModel`'s flip (`CullFlipModel`, `world.cpp`) was only listed for 0x1854 / 0x1855 / 0x1957 / 0x1959, so the type-3 dome 0x1853 was back-face culled and the lair showed black with only the pillars. DRAWDUMP at 3500 listed 0x1853 as drawn. Adding 6227 to the flip list gives the red haze of the original.
Compared against the original run under Wine on refbox (Xvfb recording of Todus.exe from the logos, ~64..72 s: red gradient dome with dark pillars behind the boss, explosion burst, red void with floating shards, then black): port shots 3340..3790 now show the same sequence. Proof for the flip itself is by behaviour (original screenshots) and the shared sky transform; the Tod_e Res_LoadModel flip list was not located (no immediate 0x1853 in a comparison; the only text reference is 0x46F249).
