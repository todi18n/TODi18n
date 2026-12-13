#!/usr/bin/env python3
"""Compare a freshly built identity bank against the previous (HOTD2-numbered) bank, resource by resource.

    python tools/check_typing_bank.py NEW.bank OLD.bank TOD_DIR

Where the content must be equal it is compared byte for byte; where the old bank held a HOTD2 id or a +0x4000 / +0x10000
namespaced id, the check applies the documented relation (docs/tod-parity/phase3/BANK-FORMAT-CHANGES.md) and reports
every violation.  Exit status 1 if anything is unexplained.  OLD is only compared against, never needed to build a bank.
"""
import hashlib
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import typing_bank_io as io

bad = []


def check(cond, what):
    if not cond:
        bad.append(what)
        if len(bad) < 60:
            print("MISMATCH", what)


def words(b):
    return struct.unpack_from("<%dI" % (len(b) // 4), b)


def main():
    new = io.read_bank(Path(sys.argv[1]).read_bytes())
    old = io.read_bank(Path(sys.argv[2]).read_bytes())
    tod = Path(sys.argv[3])
    check(new["version"] == 6 and new["complete"] == 1 and not new["issues"], "header")
    omodel, omotion = dict(old["models"]), dict(old["motions"])

    # evt
    com = (tod/"evt/comevtbl.bin").read_bytes()
    check(new["common"] == com and old["common"] == com, "common table")
    names = {0: "st1", 1: "st2", 2: "st3", 3: "st4", 4: "st5", 5: "st6", 7: "trn", 9: "end", 6: "tra", 8: "les", 10: "adv", 11: "adv2"}
    check([s[0] for s in new["stages"]] == [s[0] for s in old["stages"]], "stage list")
    id_rewritten = 0
    for (mode, c, st, routes), (omode, oc, ost, oroutes) in zip(new["stages"], old["stages"]):
        raw = (tod/"evt"/f"{names[mode]}evtbl.bin").read_bytes()
        check(c == com and st == raw, f"stage {mode}: program is not the raw file")
        # the row after the last scene is an over-read of the exe's route table (the next table's first row): it differs per
        # exe build, so only the real rows are compared
        check(routes == oroutes or (mode == 6 and routes[:-8] == oroutes[:-8]), f"stage {mode}: routes")
        check(len(ost) == len(raw) and len(oc) == len(com), f"stage {mode}: old size")
        id_rewritten += sum(1 for i in range(0, len(raw) - 3, 4) if raw[i:i+4] != ost[i:i+4])
    print(f"stages: 12 programs byte-equal to evt/*.bin ({id_rewritten} words of the old bank were id rewrites)")

    # cameras
    check(len(new["cameras"]) == len(old["cameras"]), "camera count")
    for i, ((ids, data), (oids, odata)) in enumerate(zip(new["cameras"], old["cameras"])):
        check(data == odata and [x + 0x4000 for x in ids] == oids, f"camera file {i}")

    # motions: identity; the old extra clips are slices of mot/ files
    check(all(a == b for a, b in new["motions"]) and [a for a, _ in new["motions"]] == sorted(omotion), "motion map identity / key set")
    check(not new["extra_motions"], "extra motions must be empty")
    inverse = {v: k for k, v in omotion.items() if v >= 0x4000}
    check(len(inverse) == len(old["extra_motions"]) == 95, "old extra clip count")

    # the 95 clips the old bank carried are exactly the slices of the TOD mot files (ids 0x4000 + Tod id, same ticks)
    import typing_layouts as L
    from import_typing_reference import Executable
    exe = Executable(tod/"Tod_e.exe")
    clips = {}
    for index, name in exe.names(L.MOTION_NAMES, (L.CAMERA_NAMES-L.MOTION_NAMES)//4).items():
        count = exe.i16(L.MOTION_COUNTS+index*2)
        ids = exe.read(exe.u32(L.MOTION_IDS+index*4), "<"+"h"*count)
        raw = (tod/"mot"/name).read_bytes()
        offsets = struct.unpack_from("<"+"I"*count, raw)
        bounds = sorted(set(offsets) | {len(raw)})
        ends = dict(zip(bounds, bounds[1:]))
        for mid, start in zip(ids, offsets):
            clips[mid] = (exe.i16(L.MOTION_TICKS+mid*2), raw[start:ends[start]].removesuffix(b"\xff"*4))
    for mapped, ticks, payload in old["extra_motions"]:
        check(clips.get(mapped - 0x4000) == (ticks, payload), f"extra clip {mapped:#x}")

    # resources
    def tod_name(alias):
        a = alias.decode()
        return "pol_" + a[len("pol_typing_"):] if a.startswith("pol_typing_") else a[len("typing_"):]
    oldres = {}
    for kind, fid, name, payload, models, tex, pal, can in old["resources"]:
        key = (kind, name.decode() if name.decode() in ("typing_name_font.bin", "typing_wordmark.bin") else tod_name(name))
        oldres[key] = (fid, payload, models, tex, pal, can)
    newres = {(r[0], r[2].decode()): r for r in new["resources"]}
    extra = {(0, "boss1z.bin"), (1, "boss1z.bin")}  # the only addition: a HOTD2-version file the old bank did not carry
    check(set(oldres) <= set(newres) and set(newres) - set(oldres) == extra, f"resource set differs: only old {sorted(set(oldres)-set(newres))[:5]} only new {sorted(set(newres)-set(oldres))[:5]}")
    rev_model = {v: k for k, v in omodel.items()}
    generated = 0
    for key, (fid, payload, models, tex, pal, can) in oldres.items():
        r = newres.get(key)
        if r is None:
            continue
        _, nfid, _, npayload, nmodels, ntex, npal, ncan = r
        if key[1].startswith("typing_"):
            generated += 1
            check(nfid == fid and npayload == payload and ntex == tex and npal == pal, f"generated {key}")
            continue
        check(nfid == fid - 0x10000, f"{key} file id {nfid} vs {fid:#x}")
        check(npayload == payload, f"{key} payload")
        check(len(nmodels) == len(models) and all(omodel.get(n, 0) == o for n, o in zip(nmodels, models)), f"{key} model list")
        check(ntex == tex and npal == pal and ncan == can, f"{key} texture/palette/canonical")
        if key[0] == 1 or key[0] == 0:
            check(hashlib.sha256(npayload).digest() == hashlib.sha256((tod / ("pol" if key[0] == 0 else "tex") / key[1]).read_bytes()).digest(), f"{key} vs folder")
    print(f"resources: {len(newres)} (old {len(oldres)} + boss1z pol/tex), {generated} generated assets byte-equal")

    check(new["palettes"] == old["palettes"], "palettes")
    check(new["civilian_scripts"] == old["civilian_scripts"], "civilian script roots")
    cw, ow = words(new["civilian"]), words(old["civilian"])
    diff = [(a, b) for a, b in zip(cw, ow) if a != b]
    cb = {0x482520: 0x48D9F0, 0x4825C0: 0x48DA90, 0x4826A0: 0x48DB90, 0x4826E0: 0x48DBD0}
    unexplained = [(hex(a), hex(b)) for a, b in diff if not (cb.get(a) == b or b == a + 0x4000 or omotion.get(a) == b)]
    check(len(cw) == len(ow) and not unexplained, f"civilian block: {len(unexplained)} unexplained words {unexplained[:4]}")
    print(f"civilian block: {len(diff)} words differ from the old bank, all callbacks / camera / motion ids")

    # sprites
    check(len(new["sprites"]) == len(old["sprites"]) == 0xFD5, "sprite count")
    for i, ((f, t), (of, ot)) in enumerate(zip(new["sprites"], old["sprites"])):
        check(t == ot and f == (of - 0x10000 if i < 0xF74 else of), f"sprite {i}")
    check(len(new["rewards"]) == 3, "rewards")
    for (item, model, sprite, rec), (oitem, omod, ospr, orec) in zip(new["rewards"], old["rewards"]):
        check(item == oitem and omodel[model] == omod and sprite + 0x4000 == ospr and rec == orec, f"reward {item}")
    check(sorted(omodel) == [a for a, _ in new["models"]] and all(a == b for a, b in new["models"]), "model map identity / key set")

    # audio
    check(len(new["audio"]) == len(old["audio"]), "audio count")
    files = {p: d for p, d in old["audio_files"]}
    folder = {str(p.relative_to(tod/"sound")).replace("\\", "/").lower(): p for p in (tod/"sound").rglob("*") if p.is_file()}
    missing = aliased = 0
    for (s, fl, path), (os_, ofl, opath) in zip(new["audio"], old["audio"]):
        check((s, fl) == (os_, ofl), f"audio {s:#x} id/flags")
        a, b = path.decode(), opath.decode()
        check(a.startswith("sound/") or a == "", f"audio {s:#x} path {a}")
        if b:
            if a != "sound/" + b.split("/", 1)[1].lower():
                # the old bank pointed some ids at a HOTD2 file with identical bytes under another name; the TOD table's own
                # path is the right one now (it must exist in the folder)
                check(b.startswith("Sound/") and a[6:] in folder, f"audio {s:#x}: {a} vs {b}")
                aliased += 1
            rel = a[6:]
            if rel in folder:
                if b in files:
                    check(hashlib.sha256(files[b]).digest() == hashlib.sha256(folder[rel].read_bytes()).digest(), f"audio payload {b}")
            else:
                missing += 1
                check(rel.endswith("_off.wav"), f"audio file absent: {rel}")
        else:
            check(a == "", f"audio {s:#x} empty path")
    check(not new["native_audio"] and not new["audio_files"] and not new["bindings"], "native_audio / audio_files / bindings must be empty")
    print(f"audio: {len(new['audio'])} ids, {len(old['audio_files'])} old payloads all hash-equal to sound/ files, {missing} absent _off.wav, {aliased} ids whose old HOTD2 alias path differed from the TOD table path")
    check(new["dialogue"] == old["dialogue"], "dialogue blobs")
    # identity: no namespaced id anywhere
    check(all(i < 0x4000 for ids, _ in new["cameras"] for i in ids), "camera id >= 0x4000")
    check(all(m < 0x4000 for r in new["resources"] for m in r[4]), "model id >= 0x4000")
    check(all(r[1] < 0x10000 or r[1] in (0x10300, 0x10301) for r in new["resources"]), "file id in the 0x10000 namespace")
    check(all(f < 0x10000 or f in (0x10300, 0x10301) for f, _ in new["sprites"]), "sprite file in the 0x10000 namespace")
    print("MISMATCHES:", len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
