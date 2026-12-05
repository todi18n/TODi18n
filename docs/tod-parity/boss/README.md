# Boss mode select (#14) and result page (#16): reference captures and findings (2026-11-05, night)

Captures of the original (`~/tod-work/bossmode2`, `bsel`, `bossmode2_locked`): menu Up/Down to "Boss mode", Return.

## Select screen (#14) - original
- Same background, "BOSS MODE" title, film strip, yellow frame with crosshair, boss name above the frame and grade stars as the port's HOTD2 carousel.
- **No BACK / LEVEL / START footer.** The port draws it.
- **The agent (TOD's character with the Dreamcast pack on his back and the keyboard in front, upper torso only)** stands in the lower left (x 20..180, y 320..480);
  the port draws no agent at all (`SelectAgentDraw` uses the HOTD2 agent model, which is not in the TOD bank). He walks in on entering, holds a keyboard
  pose, and on a locked entry shakes his head (motions of the HOTD2 agent: 0x31A walk in, 0x31C idle, 0x320 / 0x321 shake).
- **Bubble text (italic, in a dark green box, x 190..625, y 300..415):** "You can fight any boss in this mode. / How quickly can you defeat them?"; on a locked
  entry "You can't select this yet!" (arrows dimmed, empty frame). The port shows the HOTD2 "THIS IS THE TIME ATTACK STAGE..." text.
- Entry order: Judgment, Hierophant A, Hierophant B, Tower A, Tower B, Strength A, ... and a locked last slot (index 9) left of Judgment (wraps).
- The TOD exe's table of portrait sprites is at Tod_e 0x4DBDF8-ish (b85 Judgment, bdc Hierophant, e50, e48, dad ...); the select code itself is NOT at the
  HOTD2 address (0x425010 in Tod_e is another task) and has not been located yet.

## Result page (#16) - original (`orig-result-page.png`)
Book page: left "AGENT RANKING REPORT", "DC mode", "BOSS MODE RESULT", RANKING `3rd`, RESULT `0m,58s,10`, "SEGA TYPING PROFICIENCY" (blank), NAME ENTRY red
box, "PRESS THE ENTER KEY WHEN YOU ARE FINISHED"; right "JUDGMENT RESULT RANKING" with the boss's film portrait (top right) and the stored top-10 times
(`1st 0m,54s,01`, `2nd 0m,56s,13`, `3rd 0m,58s,10` = this run, `4th 1m,11s,40`, 5th..10th `0m,00s,00`). The times persist between runs.
Assets in the bank: `typing_scr_tod_res_boss.bin` sprites 0xA9C.. (portraits), 0xACD.. (128x32 "<BOSS> RESULT RANKING" titles).
Needs in the port: per-boss top-10 time table in the save, name entry (typed text into the box), the page itself, hook after a boss kill.
