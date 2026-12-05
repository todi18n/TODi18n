# Arcade MISSION result screen (s83)

Timed missions ("Defeat 10 zombies in 30 seconds") end in state 3 (success) or 2 (failure) of the challenge task
(`world_typing_challenge.cpp`, original `Tod_e 0x4966A0` / `0x496510`). Everything on the banner is a **sprite image**, not
rendered text: the seven glyph sprites M I S S I O N (raw ids 3513 3512 3516 3516 3512 3515 3514 at y 120) and the stamp
3051 COMPLETED (3052 FAILED) at y 146 from frame 60 on, all at depth 0.1, flags 0xA. The same sprite ids are used in every
language (the screen has no language-dependent text apart from the reward card and the "Defeat N zombies" line).

## Cause of the flicker
The stamp overlaps the lower serifs of the M and the first I. Stamp and glyphs have the same list priority and the exact same
depth, so the pass-1 sort (`ComparePass1`, CRT qsort) treats them as a tie, and the order of a tie depends on the whole list
(every model and sprite of the frame). Whenever the list changes (a body falls, a spark appears) the M/I serifs jump in front
of the stamp or behind it again. Logged with the temporary pass-1 dump: in 42 frames of the result screen the M/I were drawn
before and after the stamp about 10 times.

The original shows the same effect, much more slowly (full-res captures of the Wine game, chapter 1 mission, 25 consecutive
screen grabs: three flips, "I" serif over the stamp in the middle state, under it in the first and last), because its list
changes less. In two of three states the stamp covers the letters, which is also the submission order.

## Fix
`world_typing_challenge.cpp`: the stamp is submitted at depth 0.0999 instead of 0.1 (nearer by a hair), so it is strictly last,
independent of the list. Verified with the pass-1 dump (stamp followed by an M/I/S/O/N glyph in 0 of 27 result frames) and with
screenshots (`ctl shotseq`).

## Debug aids added
- ctl `shotseq DIR N`: the next N presented frames as DIR/NNNN.png (note: capture slows the game, so several game frames pass
  between two shots; use it for looks, not for counting flips).
- ctl `state` "civ" string ends with `chal ACTIVE/STATE/TIMER` (challenge task; state 3 = success presentation, timer 60 = card).

## Recipe
`HOTD2_WARP=1 HOTD2_AUTOTYPE=1 start_port.sh --arcade 1`: the chapter-1 alley has a 10-in-30 mission about a minute in. Original:
Wine game with the warp-patched `Todus.exe` (`warp=1 autotype=1` in todi18n.ini), Return x3 to the mode select, Return x2 starts
chapter 1; grab `import -display :NNN7` continuously, find frames by the white MISSION letters.

## Open
- Other glyph languages were not run (the sprite path does not depend on the language, but the language files of the scratch
  dir were not loaded in this session, the reward card stayed English).
- RANK popup shows a doubled "RANK" ghost for a few frames; the original does too (seen in the Wine capture), left as is.
- The rotating reward cube/diamond alternates between its face and a grey back while it turns; this is the model turning, not z-fighting.
