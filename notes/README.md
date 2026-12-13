# notes/ is historical

`progress.md`, `formats.md` and `symbols.csv` come from the HOTD2 port this project started from. Their addresses,
table locations and file lists refer to **Hod2.exe**, not to `Tod_e.exe`, and the game data they describe is HOTD2's.
Nothing in the build reads them. The formats (PRS, models, motions, cameras, events) are still a useful reference
for the shared engine, but check any address against `Tod_e.exe` before relying on it.

Current, Tod_e-based material: `docs/tod-parity/`, `docs/TOD-PARITY-PLAN.md`, `src/game/tod_globals.h`, `src/game/tod_tables.h`.
