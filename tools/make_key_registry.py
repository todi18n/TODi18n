#!/usr/bin/env python3
"""The key registry of the dictionary (docs/DICTIONARY-KEYS.md): lang/keys.json, one stable key per English entry.

  make_key_registry.py            print what updating the registry from the English banks would change
  make_key_registry.py --write    create / update lang/keys.json
  make_key_registry.py --check    verify lang/keys.json against the English banks (exit 1 if not); used by ctest
  make_key_registry.py --packs [--write | --check]    the same for the shipped pool words of every language pack (lang/LANG.keys)

The English banks are src/game/typing_word_data.inc (488 banks + the built-in lists). A key name is the bank name and a counter
(`SHORT.0014`), assigned once and never reused, never renumbered, even when the English entry is removed or reworded.

Registry format (version 1), one bank each:
  "SHORT": { "kind": "pool", "next": 42,
             "keys": [ ["SHORT.0001", "On"], ... ],        # key and the English text it was made for, in the English order
             "retired": [ ["SHORT.0007", "Off"] ] }        # keys whose English entry is gone: kept so the name is never reused
`kind` is "fixed" (entry count and order are those of English: quiz questions, paired records) or "pool" (the user can add; same rule as
DictionaryBankGrows: Z000* and the built-in lists).

Pack keys (--packs): the pool words a language pack ships (Z000* and the built-in lists of lang/LANG.bank) are not translations of
anything, so they get keys of their own, owned by the pack: `vi.Z000L010.0007`. One file per language, lang/LANG.keys, the same
format with "format": "todi18n-pack-keys" and "language". The text stored is the word's identity: its cell text, and for languages
that show symbols over it (lang/LANG.map) the symbols as characters with their spans ("mawtj|m:0:1,\u1eb7:1:3,t:3:4"). An English pack (en-*) has keys only for the pools
that differ from the English ones (en-US has 417 words in Z000L010, English 395); an equal pool uses the English keys. Updating a pack that changed works as for a pool.

Update: a fixed bank is matched in order (difflib over the English texts): equal text keeps its key, an equal-length block of other
text is a reworded entry and keeps its keys (the stored text follows), any other change retires the old keys and makes new ones and
is reported for review. A pool is matched by text (the same text twice: in order); a retired key whose text comes back is revived.
"""
import difflib
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
INC = ROOT / "src/game/typing_word_data.inc"
REGISTRY = ROOT / "lang/keys.json"


def c_string(s):
    """The bytes of a C string literal body (escapes: octal, \\", \\\\, \\n, \\t) decoded as Latin-1."""
    out, i = [], 0
    while i < len(s):
        ch = s[i]
        if ch != "\\":
            out.append(ch)
            i += 1
            continue
        i += 1
        if s[i] in "01234567":
            j = i
            while j < len(s) and j < i + 3 and s[j] in "01234567":
                j += 1
            out.append(chr(int(s[i:j], 8)))
            i = j
        else:
            out.append({"n": "\n", "t": "\t"}.get(s[i], s[i]))
            i += 1
    return "".join(out)


def english_banks():
    """{bank name: (kind, [English text of every entry])} in the file's order."""
    src = INC.read_text(encoding="utf-8")
    words = []
    body = src[src.index("kWords[] = {"):src.index("constexpr TypingWordBank kBanks")]
    for m in re.finditer(r'\{\s*(\d+),\s*(\d+),\s*"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)"\s*\}', body):
        words.append(c_string(m.group(3)))
    banks = {}
    tables = src[src.index("constexpr TypingWordBank kBanks"):]
    split = tables.index("constexpr TypingBuiltinBank kBuiltinBanks")
    for m in re.finditer(r'\{"(Z[A-Z0-9]+)",\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+)\}', tables[:split]):
        name, first, count = m.group(1), int(m.group(4)), int(m.group(5))
        banks[name] = ("pool" if name.startswith("Z000") else "fixed", words[first:first + count])
    for m in re.finditer(r'\{"([A-Z_]+)",\s*(\d+),\s*(\d+)\}', tables[split:]):
        name, first, count = m.group(1), int(m.group(2)), int(m.group(3))
        banks[name] = ("pool", words[first:first + count])   # every built-in list is a pool (DictionaryBankGrows)
    if not banks or not all(texts for _k, texts in banks.values()):
        raise SystemExit("could not read the English banks from " + str(INC))
    return banks


def name_of(bank, n):
    return f"{bank}.{n:04d}"


def counter_of(key):
    return int(key.rsplit(".", 1)[1])


def fresh(bank, texts):
    return {"kind": bank[0], "next": len(texts) + 1, "keys": [[name_of(bank[2], i + 1), t] for i, t in enumerate(texts)], "retired": []}


def update_fixed(old, texts, report, bank):
    keys = old["keys"]
    nxt = old["next"]
    retired = list(old["retired"])
    out = []
    ops = difflib.SequenceMatcher(None, [t for _k, t in keys], texts, autojunk=False).get_opcodes()
    for tag, i1, i2, j1, j2 in ops:
        if tag == "equal":
            out += keys[i1:i2]
        elif tag == "replace" and i2 - i1 == j2 - j1:
            out += [[keys[i1 + n][0], texts[j1 + n]] for n in range(i2 - i1)]
            report.append(f"{bank}: {i2 - i1} reworded entr{'y' if i2 - i1 == 1 else 'ies'} keep their keys, e.g. {keys[i1][0]}: {keys[i1][1]!r} -> {texts[j1]!r}")
        else:
            retired += keys[i1:i2]
            for t in texts[j1:j2]:
                out.append([name_of(bank, nxt), t])
                nxt += 1
            if tag != "insert" and tag != "delete":
                report.append(f"{bank}: REVIEW {i2 - i1} entries replaced by {j2 - j1} ({keys[i1][0]}...): the old keys are retired")
            else:
                report.append(f"{bank}: {j2 - j1} added" if tag == "insert" else f"{bank}: {i2 - i1} removed (retired)")
    return {"kind": "fixed", "next": nxt, "keys": out, "retired": retired}


def update_pool(old, texts, report, bank):
    nxt = old["next"]
    waiting = {}   # text -> keys not used yet, active ones first
    for k, t in old["keys"] + old["retired"]:
        waiting.setdefault(t, []).append(k)
    out, revived = [], 0
    active = {k for k, _t in old["keys"]}
    for t in texts:
        queue = waiting.get(t)
        if queue:
            k = queue.pop(0)
            revived += k not in active
            out.append([k, t])
        else:
            out.append([name_of(bank, nxt), t])
            nxt += 1
    used = {k for k, _t in out}
    retired = [[k, t] for k, t in old["keys"] + old["retired"] if k not in used]
    added, gone = sum(1 for k, _t in out if counter_of(k) >= old["next"]), len(retired) - len(old["retired"])
    if added or gone or revived:
        report.append(f"{bank}: {added} added, {max(gone, 0)} retired, {revived} revived")
    return {"kind": "pool", "next": nxt, "keys": out, "retired": retired}


def update(registry, banks, report):
    out = {}
    for name, (kind, texts) in banks.items():
        old = registry.get(name)
        if old is None:
            out[name] = fresh((kind, texts, name), texts)
            report.append(f"{name}: new bank, {len(texts)} keys")
        elif old["kind"] != kind:
            raise SystemExit(f"{name}: kind changed from {old['kind']} to {kind}; decide by hand")
        else:
            out[name] = (update_fixed if kind == "fixed" else update_pool)(old, texts, report, name)
    for name, old in registry.items():   # a bank the English data no longer has: kept whole, nothing left active
        if name not in banks:
            out[name] = {"kind": old["kind"], "next": old["next"], "keys": [], "retired": old["retired"] + old["keys"]}
            report.append(f"{name}: bank gone, {len(old['keys'])} keys retired")
    return out


def dump(registry, language=None):
    lines = ['{', '  "format": "todi18n-pack-keys",' if language else '  "format": "todi18n-keys",', '  "version": 1,'] + \
            ([f'  "language": {json.dumps(language)},'] if language else []) + ['  "banks": {']
    banks = []
    for name in sorted(registry):
        b = registry[name]
        row = lambda pairs: "[" + ", ".join(json.dumps(p, ensure_ascii=False) for p in pairs) + "]"
        body = [f'      "kind": {json.dumps(b["kind"])},', f'      "next": {b["next"]},', '      "keys": [']
        body += [f"        {json.dumps(p, ensure_ascii=False)}" + ("," if i + 1 < len(b["keys"]) else "") for i, p in enumerate(b["keys"])]
        body += ["      ],", f'      "retired": {row(b["retired"]) if len(b["retired"]) < 4 else "[" + chr(10) + ",".join(chr(10) + "        " + json.dumps(p, ensure_ascii=False) for p in b["retired"]) + chr(10) + "      ]"}']
        banks.append(f'    {json.dumps(name)}: {{\n' + "\n".join(body) + "\n    }")
    return "\n".join(lines) + "\n" + ",\n".join(banks) + "\n  }\n}\n"


def load():
    if not REGISTRY.exists():
        return {}
    data = json.loads(REGISTRY.read_text(encoding="utf-8"))
    if data.get("format") != "todi18n-keys" or data.get("version") != 1:
        raise SystemExit(f"{REGISTRY}: not a version 1 key registry")
    return data["banks"]


def check(registry, banks):
    bad = []
    seen = {}
    for name, (kind, texts) in banks.items():
        b = registry.get(name)
        if b is None:
            bad.append(f"{name}: no keys in the registry")
            continue
        if b["kind"] != kind:
            bad.append(f"{name}: kind {b['kind']} in the registry, {kind} in the code")
        if [t for _k, t in b["keys"]] != texts:
            bad.append(f"{name}: the registry's English texts differ from the English bank (run make_key_registry.py --write)")
        for k, _t in b["keys"] + b["retired"]:
            if not k.startswith(name + ".") or not k[len(name) + 1:].isdigit():
                bad.append(f"{name}: bad key name {k!r}")
            elif counter_of(k) >= b["next"]:
                bad.append(f"{name}: {k} is not below next ({b['next']}), so the name could be reused")
            if k in seen:
                bad.append(f"{k}: appears twice ({seen[k]} and {name})")
            seen[k] = name
    for name in registry:
        if name not in banks and registry[name]["keys"]:
            bad.append(f"{name}: in the registry but not in the English banks")
    return bad


# ---- pack keys

POOL_BUILTINS = ("KEYS", "SHORT", "ABBREVIATIONS")


def bank_lines(path):
    """The lines of a pack's bank file. A cell byte with bit 7 set (a Latin language's digit: French '1' is 0xB1) is not UTF-8; such a line is read
    byte for byte (Latin-1), so the word keeps a stable identity."""
    out = []
    for raw in path.read_bytes().split(b"\n"):
        try:
            out.append(raw.decode("utf-8"))
        except UnicodeDecodeError:
            out.append(raw.decode("latin-1"))
    return out


def pack_pools(code):
    """{bank: [identity of every word]} of the pool banks lang/CODE.bank ships (a placeholder bank is not a pool)."""
    symbol = {}
    mapfile = ROOT / "lang" / f"{code}.map"
    if mapfile.exists():
        for line in mapfile.read_text(encoding="utf-8").splitlines()[1:]:
            cp, glyph = line.split()
            symbol[int(glyph)] = chr(int(cp))
    pools, bank, words = {}, None, None
    for line in bank_lines(ROOT / "lang" / f"{code}.bank"):
        if line.startswith("bank "):
            parts = line.split()
            keep = (parts[1].startswith("Z000") or parts[1] in POOL_BUILTINS) and "placeholder" not in parts[3:]
            bank, words = parts[1], pools.setdefault(parts[1], []) if keep else None
        elif words is not None and line.startswith("@ ") and symbol:
            spans = [item.split(":") for item in line[2:].split()]
            if all(int(g) in symbol for g, _a, _b in spans):
                words[-1] += "|" + ",".join(f"{symbol[int(g)]}:{a}:{b}" for g, a, b in spans)
        elif words is not None and line and not line.startswith(("@", "&")):
            words.append(line.split(" ", 2)[2])
    pools = {b: w for b, w in pools.items() if w}
    if code.startswith("en-"):   # an English pack's pool that is the English pool is the English keys; only a different one has keys of its own
        english = english_banks()
        pools = {b: w for b, w in pools.items() if b not in english or [t.split("|")[0] for t in w] != english[b][1]}
    return pools


def pack_languages():
    return sorted(p.stem for p in (ROOT / "lang").glob("*.bank"))


def load_pack(code):
    path = ROOT / "lang" / f"{code}.keys"
    if not path.exists():
        return {}
    data = json.loads(path.read_text(encoding="utf-8"))
    if data.get("format") != "todi18n-pack-keys" or data.get("version") != 1 or data.get("language") != code:
        raise SystemExit(f"{path}: not a version 1 pack key file for {code}")
    return data["banks"]


def update_pack(code, old, pools, report):
    out = {}
    for name, texts in pools.items():
        label = f"{code}.{name}"
        if name not in old:
            out[name] = {"kind": "pool", "next": len(texts) + 1, "keys": [[name_of(label, i + 1), t] for i, t in enumerate(texts)], "retired": []}
            report.append(f"{label}: new, {len(texts)} keys")
        else:
            out[name] = update_pool(old[name], texts, report, label)
    for name, b in old.items():
        if name not in pools:
            out[name] = {"kind": "pool", "next": b["next"], "keys": [], "retired": b["retired"] + b["keys"]}
            report.append(f"{code}.{name}: bank gone, {len(b['keys'])} keys retired")
    return out


def check_pack(code, registry, pools):
    bad = []
    for name, texts in pools.items():
        b = registry.get(name)
        if b is None or [t for _k, t in b["keys"]] != texts:
            bad.append(f"{code}.{name}: keys missing or out of date (run make_key_registry.py --packs --write)")
            continue
        for k, _t in b["keys"] + b["retired"]:
            if not k.startswith(f"{code}.{name}.") or counter_of(k) >= b["next"]:
                bad.append(f"{code}.{name}: bad key {k!r}")
    seen = [k for b in registry.values() for k, _t in b["keys"] + b["retired"]]
    if len(seen) != len(set(seen)):
        bad.append(f"{code}: a key name appears twice")
    return bad


def main_packs():
    problems, report, total = [], [], 0
    for code in pack_languages():
        pools = pack_pools(code)
        old = load_pack(code)
        if "--check" in sys.argv:
            problems += check_pack(code, old, pools)
            total += sum(len(b["keys"]) for b in old.values())
            continue
        new = update_pack(code, old, pools, report)
        total += sum(len(b["keys"]) for b in new.values())
        if "--write" in sys.argv and new and (new != old or not (ROOT / "lang" / f"{code}.keys").exists()):
            (ROOT / "lang" / f"{code}.keys").write_text(dump(new, code), encoding="utf-8")
    if "--check" in sys.argv:
        for line in problems[:40]:
            print("FAIL", line)
        print(f"pack keys: {total} keys in {len(pack_languages())} packs" + (f", {len(problems)} problems" if problems else ", ok"))
        sys.exit(1 if problems else 0)
    for line in report[:80]:
        print(line)
    print(f"pack keys: {total} keys in {len(pack_languages())} packs" + (" (written)" if "--write" in sys.argv else ""))


def main():
    if "--packs" in sys.argv:
        main_packs()
        return
    banks = english_banks()
    registry = load()
    if "--check" in sys.argv:
        bad = check(registry, banks)
        for line in bad[:40]:
            print("FAIL", line)
        print(f"key registry: {sum(len(b['keys']) for b in registry.values())} keys in {len(registry)} banks" + (f", {len(bad)} problems" if bad else ", ok"))
        sys.exit(1 if bad else 0)
    report = []
    new = update(registry, banks, report)
    if registry:
        for line in report[:60]:
            print(line)
        if not report:
            print("registry is up to date")
    else:
        print(f"new registry: {sum(len(t) for _k, t in banks.values())} keys in {len(banks)} banks")
    if "--write" in sys.argv:
        REGISTRY.write_text(dump(new), encoding="utf-8")
        print("wrote", REGISTRY)


if __name__ == "__main__":
    main()
