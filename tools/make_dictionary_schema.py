#!/usr/bin/env python3 -I
"""Writes lang/todi18n-dictionary.schema.json (JSON Schema 2020-12) for the Configuration Mode dictionary files, from the bank
table in src/game/typing_word_data.inc, and optionally checks a dictionary file against it (small built-in checker that
understands exactly the keywords this schema uses, so no jsonschema package is needed).

  make_dictionary_schema.py [--write]          regenerate the schema file
  make_dictionary_schema.py --check FILE.json  validate FILE against it
"""
import json, re, sys, pathlib

root = pathlib.Path(__file__).resolve().parent.parent
inc = (root / "src/game/typing_word_data.inc").read_text()
banks = re.findall(r'\{"(\w+)", (\d+), (\d+), (\d+)u?, (\d+)u?\}', inc[inc.index("kBanks[]"):])
prefix = {}
for name, group, *_ in banks:
    prefix.setdefault(int(group), set()).add(re.match(r"([A-Z]+\d+L)", name).group(1))
assert len(prefix[3]) == 1 and len(prefix[8]) == 1, prefix
QUIZ, SURVEY = prefix[3].pop(), prefix[8].pop()

TEXT = {"type": "string", "minLength": 1, "maxLength": 320,
        "description": "Real Unicode text, 1..80 characters the language can type (the game checks this on import)."}
MEASURE = {"type": "integer", "minimum": 0, "maximum": 65535, "description": "Optional; computed from the text when absent."}

SYMBOLS = {"type": "array", "items": {"type": "string", "pattern": r"^.+:[0-9]+:[0-9]+$"}, "minItems": 1,
           "description": "Reference-line languages (ja zh yue wuu): the symbols shown for the text, each \"symbol:start:end\" "
                          "with start..end the cells of the text (transliteration) that the symbol stands for. Together they "
                          "must cover the whole text in order."}

ADDED = {"type": "boolean",
         "description": "Optional; true marks an entry the user added (only in banks that can grow). In a bank where any entry "
                        "carries this key, entries without it are shipped ones; files without the key in a bank are read by the "
                        "old rule (larger than the shipped bank and text not among the shipped words)."}

ENGLISH = {"type": "boolean",
           "description": "Optional; true marks an entry that still is the game's English text, given as that English text (Latin letters as "
                          "they are) even in a language whose own letters replace them. Meant for a translator: replace the text and drop the key. "
                          "Every entry of a bank listed under the top-level \"fallback\" is such an entry without the key."}

def record(extra=None, required=("text",)):
    props = {"text": TEXT, "measure": MEASURE, "symbols": SYMBOLS, "added": ADDED, "english": ENGLISH}
    props.update(extra or {})
    return {"type": "object", "properties": props, "required": list(required), "additionalProperties": False}

plain = record()
answer = record({"weight": {"type": "integer", "minimum": 0, "maximum": 2,
                            "description": "Ending weight: the weights of the answers the player picks are added up; "
                                           ">4 gives ending 0, <=2 ending 1, otherwise ending 2."}}, ("text", "weight"))
schema = {
    "$schema": "https://json-schema.org/draft/2020-12/schema",
    "title": "todi18n dictionary",
    "description": "Word lists of one language for the Typing of the Dead port's Configuration Mode.",
    "type": "object",
    "properties": {
        "format": {"const": "todi18n-dictionary"},
        "version": {"const": 1},
        "language": {"type": "string", "minLength": 1},
        "languageName": {"type": "string"},
        "game": {"type": "string"},
        "fallback": {"type": "array", "items": {"type": "string"}, "uniqueItems": True,
                     "description": "Optional. Names of the banks in \"banks\" that still are the game's built-in English text because the language "
                                    "pack does not translate them yet. Informational: the content decides, so a listed bank whose text was changed "
                                    "is a translation, and an unlisted bank that equals the English text is no edit either. Files without this "
                                    "key (older exports) load the same."},
        "banks": {
            "type": "object",
            "patternProperties": {
                f"^{QUIZ}\\d+$": {
                    "type": "object",
                    "description": "Quiz. The player must type the first letter of one of three answers: one correct answer, "
                                   "two wrong ones, all with different first letters. Correct and wrong answers are different "
                                   "lists, never told apart by position.",
                    "properties": {
                        "question": plain,
                        "correct": {"type": "array", "items": plain, "minItems": 8, "maxItems": 8},
                        "wrong": {"type": "array", "items": plain, "minItems": 1},
                    },
                    "required": ["question", "correct", "wrong"], "additionalProperties": False},
                f"^{SURVEY}\\d+$": {
                    "type": "object",
                    "description": "Emperor's survey: a question and three answers, each with an ending weight.",
                    "properties": {"question": plain, "answers": {"type": "array", "items": answer, "minItems": 3, "maxItems": 3}},
                    "required": ["question", "answers"], "additionalProperties": False},
            },
            "additionalProperties": {"type": "array", "items": {"oneOf": [{"type": "string", "minLength": 1}, plain]},
                                     "description": "Every other bank: a list of words or lines in the game's order."},
        },
    },
    "required": ["format", "version", "language", "banks"],
    "additionalProperties": False,
}
out = root / "lang/todi18n-dictionary.schema.json"

def check(value, s, path="$", errors=None):
    errors = [] if errors is None else errors
    def err(m): errors.append(f"{path}: {m}")
    if "const" in s and value != s["const"]: err(f"must be {s['const']!r}"); return errors
    if "oneOf" in s:
        ok = 0
        for alt in s["oneOf"]:
            if not check(value, alt, path, []): ok += 1
        if ok != 1: err("matches none of the allowed forms")
        return errors
    t = s.get("type")
    kinds = {"object": dict, "array": list, "string": str, "integer": int, "boolean": bool}
    if t and (not isinstance(value, kinds[t]) or (isinstance(value, bool) and t != "boolean")): err(f"must be a {t}"); return errors
    if t == "string":
        if len(value) < s.get("minLength", 0) or len(value) > s.get("maxLength", 1 << 30): err("length out of range")
        if "pattern" in s and not re.search(s["pattern"], value): err("does not match " + s["pattern"])
    if t == "integer" and not (s.get("minimum", -1 << 62) <= value <= s.get("maximum", 1 << 62)): err("out of range")
    if t == "array":
        if not s.get("minItems", 0) <= len(value) <= s.get("maxItems", 1 << 30): err(f"needs {s.get('minItems', 0)}..{s.get('maxItems', 'any')} entries, has {len(value)}")
        for i, v in enumerate(value): check(v, s["items"], f"{path}[{i}]", errors) if "items" in s else None
    if t == "object":
        for r in s.get("required", []):
            if r not in value: err(f"missing {r!r}")
        for k, v in value.items():
            if k in s.get("properties", {}): check(v, s["properties"][k], f"{path}.{k}", errors); continue
            hit = [p for pat, p in s.get("patternProperties", {}).items() if re.search(pat, k)]
            if hit: check(v, hit[0], f"{path}.{k}", errors)
            elif s.get("additionalProperties") is False: err(f"unknown key {k!r}")
            elif isinstance(s.get("additionalProperties"), dict): check(v, s["additionalProperties"], f"{path}.{k}", errors)
    return errors

if len(sys.argv) == 3 and sys.argv[1] == "--check":
    errors = check(json.load(open(sys.argv[2], encoding="utf-8")), schema)
    print("\n".join(errors[:20]) or "valid")
    sys.exit(1 if errors else 0)
out.write_text(json.dumps(schema, indent=2, ensure_ascii=False) + "\n")
print("wrote", out)
