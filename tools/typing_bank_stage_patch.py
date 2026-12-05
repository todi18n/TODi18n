#!/usr/bin/env python3
"""Apply an importer fix to an existing prepared bank without regenerating it.

  typing_bank_stage_patch.py OLD_IMPORT.bank NEW_IMPORT.bank TARGET.bank OUT.bank

OLD_IMPORT and NEW_IMPORT are banks produced from the SAME source data by the importer before / after a fix to the
event-program conversion (tools/import_typing_reference.py with typing_actor_schemas.py / typing_enemy_schemas.py). Every byte
of a stage's event program (common table, stage table, route table) that differs between the two is copied into TARGET.
That bank may come from other source data (the shipped one is built from the UK release, a fresh import from the US
retail ISO): the stage layouts are the same size, only the converted words move. A byte of TARGET that does not equal the
old import's byte is reported (it would mean TARGET differs from the old import exactly where the fix wrote).

Other sections (audio, resources, civilians, ...) are left exactly as they are in TARGET, so the audio sections the
repository cannot rebuild survive.

Used for the chapter 3 fixes (2026-11-20): the scripts of the agents on the boat and of the boat zombies kept the reference's
own motion / path / camera ids after the first end command of a player-count branch (op 0xA n ... end ... op 0xA -2), and
the riders' jump lists were never converted.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import typing_bank_io as io  # noqa: E402


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    old = io.read_bank(Path(sys.argv[1]).read_bytes())
    new = io.read_bank(Path(sys.argv[2]).read_bytes())
    raw = Path(sys.argv[3]).read_bytes()
    target = io.read_bank(raw)
    if io.write_bank(target) != raw:
        sys.exit("TARGET does not round-trip through typing_bank_io")
    if [s[0] for s in old["stages"]] != [s[0] for s in target["stages"]] != [s[0] for s in new["stages"]]:
        sys.exit("the banks do not hold the same stages")
    patched = conflicts = 0
    stages = []
    for t, o, n in zip(target["stages"], old["stages"], new["stages"]):
        blobs = list(t[1:])
        for i in (1, 2, 3):
            if o[i] == n[i]:
                continue
            if not len(blobs[i - 1]) == len(o[i]) == len(n[i]):
                sys.exit(f"stage {t[0]} part {i}: the sizes differ, the layouts are not the same")
            b = bytearray(blobs[i - 1])
            for j in range(len(b)):
                if o[i][j] != n[i][j]:
                    conflicts += b[j] != o[i][j]
                    b[j] = n[i][j]
                    patched += 1
            blobs[i - 1] = bytes(b)
        stages.append((t[0],) + tuple(blobs))
    target["stages"] = stages
    Path(sys.argv[4]).write_bytes(io.write_bank(target))
    print(f"patched {patched} bytes; {conflicts} of them differed from the old import already")


if __name__ == "__main__":
    main()
