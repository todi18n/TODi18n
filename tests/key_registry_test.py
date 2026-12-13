#!/usr/bin/env python3
"""tools/make_key_registry.py: the registry file matches the English banks, and the migration keeps keys stable."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import make_key_registry as mk  # noqa: E402


def keys_of(b):
    return [k for k, _t in b["keys"]]


def build(kind, texts, bank="B"):
    return mk.fresh((kind, texts, bank), texts)


def update(old, kind, texts, bank="B"):
    report = []
    new = (mk.update_fixed if kind == "fixed" else mk.update_pool)(old, texts, report, bank)
    return new, report


# the real registry
bad = mk.check(mk.load(), mk.english_banks())
assert not bad, bad

# fixed bank: an inserted entry gets a new key, the others keep theirs, order follows English
old = build("fixed", ["a", "b", "c"])
assert keys_of(old) == ["B.0001", "B.0002", "B.0003"]
new, _ = update(old, "fixed", ["a", "x", "b", "c"])
assert keys_of(new) == ["B.0001", "B.0004", "B.0002", "B.0003"] and new["next"] == 5

# fixed bank: a removed entry is retired and its name is never used again
new, _ = update(old, "fixed", ["a", "c"])
assert keys_of(new) == ["B.0001", "B.0003"] and new["retired"] == [["B.0002", "b"]]
again, _ = update(new, "fixed", ["a", "q", "c"])
assert keys_of(again) == ["B.0001", "B.0004", "B.0003"] and again["next"] == 5

# fixed bank: a reworded entry (same place, same count) keeps its key and the stored text follows
new, report = update(old, "fixed", ["a", "B!", "c"])
assert keys_of(new) == keys_of(old) and new["keys"][1][1] == "B!" and any("reworded" in r for r in report)

# fixed bank: a moved entry is a removal and an insertion (reported); a changed block of another size is flagged for review
new, report = update(old, "fixed", ["c", "a", "b"])
assert keys_of(new) == ["B.0004", "B.0001", "B.0002"] and new["retired"] == [["B.0003", "c"]]   # c moved: its old key is retired
new, report = update(old, "fixed", ["a", "y", "z", "c"])
assert any("REVIEW" in r for r in report) and "B.0002" in [k for k, _t in new["retired"]]

# pool: matched by text, a repeated text in order, new text new key, gone text retired, a returning text revives its key
pool = build("pool", ["On", "Off", "On"])
new, _ = update(pool, "pool", ["Off", "On", "Hi", "On"])
assert keys_of(new) == ["B.0002", "B.0001", "B.0004", "B.0003"] and new["next"] == 5
new, _ = update(pool, "pool", ["On", "On"])
assert keys_of(new) == ["B.0001", "B.0003"] and new["retired"] == [["B.0002", "Off"]]
back, report = update(new, "pool", ["On", "Off", "On"])
assert keys_of(back) == ["B.0001", "B.0002", "B.0003"] and back["retired"] == [] and any("revived" in r for r in report)

# pack keys: every shipped pack has current keys; a changed pack keeps the keys of the words it still has
for code in mk.pack_languages():
    pools = mk.pack_pools(code)
    assert (pools or code == "en-GB") and not mk.check_pack(code, mk.load_pack(code), pools), code
vi = mk.pack_pools("vi")
assert vi["Z000L010"][0] == "ai|a:0:1,i:1:2" and any(w.startswith("mawtj|m:0:1,\u1eb7:1:3,t:3:4") for w in vi["Z000L010"])   # symbols as characters
assert mk.pack_pools("en-GB") == {} and "Z000L010" in mk.pack_pools("en-US")   # only a pool that differs from the English one has keys
old = mk.load_pack("vi")
changed = {b: list(w) for b, w in vi.items()}
dropped = changed["Z000L010"].pop(2)
changed["Z000L010"].append("newword|n:0:1")
report = []
new = mk.update_pack("vi", old, changed, report)
keys = {t: k for k, t in new["Z000L010"]["keys"]}
assert keys["ai|a:0:1,i:1:2"] == "vi.Z000L010.0001" and keys["newword|n:0:1"] == "vi.Z000L010.%04d" % old["Z000L010"]["next"]
assert [k for k, t in new["Z000L010"]["retired"]] == ["vi.Z000L010.0003"] and dropped.startswith("ba")

# dump / load round trip
text = mk.dump({"B": back})
import json  # noqa: E402
assert json.loads(text)["banks"]["B"]["keys"] == back["keys"]
print("key_registry_test ok")
