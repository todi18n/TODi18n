# Working rules

- Use absolute paths with `rm`; never `rm` with wildcards in a relative directory.
- Ask before pushing; commit locally in small steps. Never `git add -A` when other sessions may have untracked files.
- Never compile on the Raspberry Pi 1 target; cross-compile on the laptop and copy finished binaries.
- The game data (`Tod_e.exe` and its folders) is never modified or committed; the app reads a pristine US install.
- Keep the README overview brief; details belong in `docs/`.
