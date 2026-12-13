# The original's save files - there are none (2026-12-04, worktree p3w-training)

Question: where does the original Typing of the Dead (Tod_e.exe, English PC build, 2001) store save / score data, and should the port import it?
Answer: **it stores nothing.** Evidence, static and dynamic:

## Static (Tod_e.exe)
- Kernel32 imports for files: CreateFileA 0x4DA05C, GetFileSize, ReadFile 0x4DA08C, WriteFile 0x4DA06C, GetFileTime / SetFileTime, DeleteFileA,
  GetPrivateProfile{Int,String}A. No registry (no ADVAPI32 Reg*), no SHGetFolderPath, no CreateDirectory / FindFirstFile / CopyFile / MoveFile, no CRT
  fopen / fwrite strings (the CRT would also call CreateFileA).
- All 13 CreateFileA call sites: 0x40E3DF, 0x45311A, 0x476140, 0x47CBF7, 0x47CCFD, 0x47CD8B, 0x487B5A, 0x487CF6, 0x487EEC, 0x487FEF, 0x492A4E, 0x49359D
  open with GENERIC_READ (0x80000000) / OPEN_EXISTING (3) - the data loaders (evt, mot, pol, tex, word, cam). Only 0x4ADC7A / 0x4ADD76 (function 0x4ADCD0, called from
  0x4AE2D0 at 0x4AE2F3) use GENERIC_WRITE: a copy-protection stamp that writes 0xB00 bytes to `pol/bg_adv19.bin`, `tex/scr_tod_itm_itamidome2.bin`,
  `pol/komono_0.bin`, `pol/tv2.bin` and resets their file times to those of `pol/zstin.bin`. That is not save data (and it did not run in the test below).
- WriteFile has exactly one call site (0x4ADD58, the stamp). The GetPrivateProfile imports have no call site in the game code (D3DX / hglCore.ini only).
- The string "TOD SAVE DATA" / "THE TYPING OF THE DEAD" at 0x4DA82C (a Dreamcast VMS header left in the data) has no reference anywhere (no pointer, no push).
- Persistence in the PC build is the **Password Entry** screen (docs/tod-parity/password/PASSWORDS.md: 12 passwords set unlock flags); unlock counters, grades, rankings
  live in RAM only (0x813xxx, 0xA0xxxx, 0xA3Cxxx) and are lost on exit.

## Dynamic (original on refbox, Wine, own prefix, WINEDEBUG=+file)
Run: title -> menu -> Arcade -> Mode Select -> Training Mode, 210 s with no input (TIME UP, 8 hits), Result Report book, GAME OVER; before that Story chapter 1 intro.
- 413 distinct files in the game directory were opened, none with write access or a create / truncate disposition.
- The file list (names, sizes) and mtimes of the game directory are identical before and after; no new file anywhere under it; `hglCore.ini` is looked up (absent) only.
- The Wine prefix changed only in Wine's own font key timestamp (`[Software\Wine\Fonts]`); no game registry key.
- Not reached: the Arcade name entry after a ranked run (static analysis covers it: no writer exists).

## Decision
Nothing to import: there is no save format to read. The port keeps its own runtime files (owner decision: clean break). No reader was written.
