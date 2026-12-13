"""Read and write the prepared `typing_reference.bank` (format TOTDREF1, written by import_typing_reference.py).

Version 6 (Phase 3) has the same section order as version 5 but Tod ids everywhere; see docs/tod-parity/phase3/BANK-FORMAT-CHANGES.md.

`read_bank` returns every section as plain Python data and `write_bank` serialises it again byte for byte, so a bank can
be extended (new event stages) without the original executable.  Keep the section order in sync with the writer at the end
of import_typing_reference.py and with TypingReference::Load (src/game/typing_reference.cpp).
"""
import struct


def read_bank(data: bytes) -> dict:
    if data[:8] != b"TOTDREF1":
        raise ValueError("not a TOTDREF1 bank")
    p = [8]

    def word():
        v = struct.unpack_from("<I", data, p[0])[0]
        p[0] += 4
        return v

    def blob():
        n = word()
        d = data[p[0]:p[0] + n]
        p[0] += n
        return d

    r = {}
    version, complete, nissues, nstages, ncams, nmot, nextra, nres, npal = (word() for _ in range(9))
    if version not in (5, 6):
        raise ValueError(f"unsupported bank version {version}")
    r["version"], r["complete"] = version, complete
    r["issues"] = [blob() for _ in range(nissues)]
    r["common"] = blob()
    r["stages"] = []
    for _ in range(nstages):
        mode = word()
        r["stages"].append((mode, blob(), blob(), blob()))
    r["cameras"] = []
    for _ in range(ncams):
        ids = [word() for _ in range(word())]
        r["cameras"].append((ids, blob()))
    r["motions"] = [(word(), word()) for _ in range(nmot)]
    r["extra_motions"] = []
    for _ in range(nextra):
        r["extra_motions"].append((word(), word(), blob()))
    r["resources"] = []
    for _ in range(nres):
        kind, file_id, name, payload = word(), word(), blob(), blob()
        models = [word() for _ in range(word())]
        r["resources"].append((kind, file_id, name, payload, models, blob(), blob(), blob()))
    r["palettes"] = [data[p[0] + 32 * i:p[0] + 32 * i + 32] for i in range(npal)]
    p[0] += 32 * npal
    if word() != 0x02000000:
        raise ValueError("civilian marker missing")
    r["civilian"] = blob()
    r["civilian_scripts"] = [word() for _ in range(word())]
    r["sprites"] = [(word(), word()) for _ in range(word())]
    if word() != 3:
        raise ValueError("unexpected reward count")
    r["rewards"] = []
    for _ in range(3):
        item, model, sprite = word(), word(), word()
        r["rewards"].append((item, model, sprite, data[p[0]:p[0] + 12]))
        p[0] += 12
    r["models"] = [(word(), word()) for _ in range(word())]
    r["audio"] = [(word(), word(), blob()) for _ in range(word())]
    r["native_audio"] = [(word(), word()) for _ in range(word())]
    r["audio_files"] = [(blob(), blob()) for _ in range(word())]
    r["dialogue"] = [blob() for _ in range(5)]
    r["bindings"] = [(word(), word(), word(), word()) for _ in range(word())]
    if p[0] != len(data):
        raise ValueError(f"{len(data) - p[0]} trailing bytes")
    return r


def write_bank(r: dict) -> bytes:
    out = bytearray(b"TOTDREF1")

    def word(v):
        out.extend(struct.pack("<I", v & 0xFFFFFFFF))

    def blob(d):
        word(len(d))
        out.extend(d)

    word(r["version"]); word(r["complete"]); word(len(r["issues"])); word(len(r["stages"])); word(len(r["cameras"]))
    word(len(r["motions"])); word(len(r["extra_motions"])); word(len(r["resources"])); word(len(r["palettes"]))
    for row in r["issues"]:
        blob(row)
    blob(r["common"])
    for mode, stage_common, stage, routes in r["stages"]:
        word(mode); blob(stage_common); blob(stage); blob(routes)
    for ids, payload in r["cameras"]:
        word(len(ids))
        for i in ids:
            word(i)
        blob(payload)
    for old, mapped in r["motions"]:
        word(old); word(mapped)
    for mapped, ticks, payload in r["extra_motions"]:
        word(mapped); word(ticks); blob(payload)
    for kind, file_id, name, payload, models, textures, palettes, canonical in r["resources"]:
        word(kind); word(file_id); blob(name); blob(payload)
        word(len(models))
        for m in models:
            word(m)
        blob(textures); blob(palettes); blob(canonical)
    for palette in r["palettes"]:
        out.extend(palette)
    word(0x02000000); blob(r["civilian"]); word(len(r["civilian_scripts"]))
    for a in r["civilian_scripts"]:
        word(a)
    word(len(r["sprites"]))
    for f, t in r["sprites"]:
        word(f); word(t)
    word(3)
    for item, model, sprite, raw in r["rewards"]:
        word(item); word(model); word(sprite); out.extend(raw)
    word(len(r["models"]))
    for old, mapped in r["models"]:
        word(old); word(mapped)
    word(len(r["audio"]))
    for sound, flags, path in r["audio"]:
        word(sound); word(flags); blob(path)
    word(len(r["native_audio"]))
    for old, mapped in r["native_audio"]:
        word(old); word(mapped)
    word(len(r["audio_files"]))
    for path, payload in r["audio_files"]:
        blob(path); blob(payload)
    for d in r["dialogue"]:
        blob(d)
    word(len(r["bindings"]))
    for row in r["bindings"]:
        for v in row:
            word(v)
    return bytes(out)
