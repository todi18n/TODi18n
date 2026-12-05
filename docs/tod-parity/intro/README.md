# "TYPE OR DIE!" card (open)

Original sequence after the Goldman scene (end of mode 10): black -> "TYPE OR DIE!" typed out word by word
(TYPE / TYPE OR / TYPE OR DI / TYPE OR DIE!, dark red with black outline, drifting, on a blurred orange mottled
texture, ~3.5 s; see `type-or-die-card.png`) -> zombie close-up -> camera pulls back to the bird's-eye Venice
street with PRESS ENTER KEY -> logos fade in.

Port: mode 10 ends and the finished title appears at once; card and pull-back are missing.

Findings:
- No "TYPE OR DIE" string in Tod_e.exe (only a subtitle) and not in komono_title.bin.
- Actor 0x50 (Tod_e 0x4AA5E0, kinds 12..16, sprite bases 0x29/0x2D/0x31/0x35/0x39, 4 pieces each, spawned at
  frames 0/0x78/0x7D/0x82/0x87/0x8C/0x91, dies after 0xA0 frames) is the **name card** effect ("James",
  "Gary", "Harry & Amy", "Goldman"), not the TYPE OR DIE card.
- So the card comes from something else in the end of the advevtbl program or the title mode; still to find.

## Update (title mode, Todus 0x496A60..0x497300)
The card is part of the **title mode**, not the story: the title counter (0xA0FB84) runs 0..0x564 and only starts at 0x35C when
the title is entered by an Enter skip (flag 0x5EDAB8 set by 0x40E840). After the natural end of mode 10 it starts at 0:
- camera path 0x12 (bank 0x4012) from tick 0: first a close-up of a shop wall at (-1070, 14.3, -519.3);
- ten typed letters: at counter 60,80,90,100,180,190,260,270,300,320 (table 0x5E4654) the title task plays sound 0x836A9 (typing)
  and un-hides mesh `table[0x5E467C][i]+2` = 4,3,5,7,6,8,9,10,11,2 of the model of the actor 0x1CFA ("TYPE OR DIE!" = 10 letters);
  hiding = material sphere centre y set to -1 (0x497080);
- the actor 0x1CFA (12 meshes, 4.5 wide) stands at (-1070, 13.5, -521), animated (motion id 0x3EA?) - the zombie close-up;
- ten small walkers (model 0x439, table 0x588040) and the logos fade in over counter 0x320..0x35C (alpha (c-0x320)/60), title voice at 0x320.
Port state (2026-11-06): **done** - after the natural end of mode 10 the title runs from tick 0: camera close-up on the back of the zombie
(actor kind 7, motion 0x3EA, yaw 0x8000, pos (-1070.25, 13.52, -521.56), node 1 = model 0x1CFA whose meshes 2..11 are the ten glyph quads
printed on his lower back), the letters are un-hidden with a key-stroke sound at counters 60..320 (`WorldDraw::meshHide`,
`TodTitleLetterMask`), at 480 he drops to the street and turns (motion 0x428, voice), the camera pulls back, the logos fade in 0x320..0x35C.
Differences left: the seven street zombies (kind 7, motion 0x439, table 0x588040) are ported,
`HOTD2_TITLE_FULL=1` / `HOTD2_TITLE_TICK=n` start the title directly for tests.

## Sound (measured on the original, 2026-11-06)
Original patched with `~/tod-work/orig_card.sh` (copy of Todus.exe with the three Enter-skip writes of flag 0x5EFB78 changed from 1 to 0 at
0x40EABD / 0x40EB31 / 0x40EB5F, so Enter in the intro starts the title at counter 0 = the card; Wine `Audio=pulse` and `todi18n.ini` volumes
10 needed to hear/record it, `pw-record --target <speaker sink>`). The counter runs at **60 per second**. Recorded: ten ~0.2 s key strokes at
counter 60,80,90,100,180,190,260,270,300,320, the zombie sound at 480 / 600, the title voice at 800.
Port bug found with it: in the title `cfg.portTyping` is off, so `TypingSound()` passed raw ids to the HOD2 table (silent keys, HOD voice);
the title code now plays `id | kTypingSoundFlag` (keys = typing2.wav, zombie = COMMON2/zombie_002). Still different: port keys are 0.05 s,
the original's 0.2 s; port is far quieter (settings master/sfx = 5).
