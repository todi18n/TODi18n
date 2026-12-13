#!/usr/bin/env python3
"""ctest: tools/bake_translations bakes a translations file into a copy of the French pack.
Usage: check_bake_translations.py BAKE_EXE LANGDIR"""
import filecmp, json, os, shutil, subprocess, sys, tempfile

exe, lang = sys.argv[1], sys.argv[2]
with tempfile.TemporaryDirectory() as tmp:
    pack = os.path.join(tmp, "lang")
    os.mkdir(pack)
    for name in os.listdir(lang):
        if name.startswith("fr.") or name == "keys.json":
            shutil.copy(os.path.join(lang, name), pack)
    original = open(os.path.join(pack, "fr.bank"), "rb").read()
    records = [{"key": "ZE04L108.000%d" % (i + 1), "text": t} for i, t in enumerate(["Un", "Deux", "Trois 3", "Quatre ça"])]
    path = os.path.join(tmp, "in.json")
    json.dump({"format": "todi18n-translations", "version": 1, "language": "fr", "translations": records}, open(path, "w", encoding="utf-8"), ensure_ascii=False)
    run = subprocess.run([exe, pack, "fr", path], capture_output=True, text=True)
    if run.returncode:
        sys.exit("bake failed: " + run.stderr + run.stdout)
    baked = open(os.path.join(pack, "fr.bank"), "rb").read()
    lines = baked.split(b"\n")
    at = lines.index(b"bank ZE04L108 4")
    texts = [l.split(b" ", 2)[2] for l in lines[at + 1:at + 5]]
    # "3" is the digit cell (bit 7 set), the c-cedilla the language's own cell
    if texts[0] != b"Un" or texts[1] != b"Deux" or texts[2] != b"Trois \xb3":
        sys.exit("unexpected baked words: %r" % texts)
    # every other bank is as it was
    def sections(data):
        out, name = {}, None
        for l in data.rstrip(b"\n").split(b"\n"):
            if l.startswith(b"bank "):
                name = l.split(b" ")[1]
            if name:
                out[name] = out.get(name, b"") + l + b"\n"
        return out
    before, after = sections(original), sections(baked)
    changed = [n for n in after if before.get(n) != after[n]]
    if changed != [b"ZE04L108"]:
        sys.exit("banks changed: %r" % changed)
    # baking the same file again changes nothing
    run = subprocess.run([exe, pack, "fr", path], capture_output=True, text=True)
    if run.returncode or open(os.path.join(pack, "fr.bank"), "rb").read() != baked:
        sys.exit("second bake differs: " + run.stderr)

# a joined script: the baked words get a glyph line per word (what the importer writes for the pack's own words)
with tempfile.TemporaryDirectory() as tmp:
    pack = os.path.join(tmp, "lang")
    os.mkdir(pack)
    for name in os.listdir(lang):
        if name.startswith("ar.") or name == "keys.json":
            shutil.copy(os.path.join(lang, name), pack)
    path = os.path.join(tmp, "in.json")
    json.dump({"format": "todi18n-translations", "version": 1, "language": "ar",
               "translations": [{"key": "ZE04L108.000%d" % (i + 1), "text": t} for i, t in enumerate(["كلب", "قطة", "بيت", "شمس"])]},
              open(path, "w", encoding="utf-8"), ensure_ascii=False)
    run = subprocess.run([exe, pack, "ar", path], capture_output=True, text=True)
    if run.returncode:
        sys.exit("bake ar failed: " + run.stderr + run.stdout)
    lines = open(os.path.join(pack, "ar.bank"), "rb").read().split(b"\n")
    at = lines.index(b"bank ZE04L108 4")
    if [l[:2] for l in lines[at + 2:at + 9:2]] != [b"& "] * 4:
        sys.exit("no glyph lines after the baked Arabic words: %r" % lines[at:at + 9])
print("bake_translations ok")
