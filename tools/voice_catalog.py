#!/usr/bin/env python3
"""Build / refresh the voice-line translation catalogue (lang/voice-lines.json).

One JSON object per spoken instructor line of the typing tutorial:

  english      the spoken English phrase (transcribed with faster-whisper from the original WAV)
  language     ISO 639-1 code of the target language ("de")
  translation  the target-language text; "TODO" until edited by hand
  description  where the line is used (lesson / group / what is on screen)

plus the keys the other tools need to find the line again:

  id           game sound id (hex string), the key the game looks the line up by
  file         the line's path inside the bank, e.g. voice/org/tod_l1r_1_001.wav
  seconds      length of the original recording

Re-running keeps every existing `translation` (and a hand-edited `description` / `english`): rows are merged by (id, language).

  ~/.whisper-env/bin/python tools/voice_catalog.py BANK lang/voice-lines.json --game TODDIR [--language de] [--model medium] [--no-transcribe]

BANK is game/typing_reference.bank of a built install. Needs numpy-free stdlib only, plus faster_whisper for the transcription.
"""
import argparse, io, json, os, re, struct, sys, wave
from pathlib import Path

PLACEHOLDER = "TODO"


def read_bank_voices(bank_path, game_dir):
    """-> {sound id: path} for the instructor lines (0x20xxxxxx, tod_*) listed in the bank, {path: wav bytes} read from the game folder
    (the bank no longer carries the WAVs; its paths are "sound/voice/org/tod_*.wav", the files' case differs, so they are found case-blind)."""
    data = Path(bank_path).read_bytes()
    ids = {}
    for m in re.finditer(rb"sound/voice/org/tod_[A-Za-z0-9_./ -]+\.wav", data, re.I):
        s = m.start()
        if s < 12 or struct.unpack_from("<I", data, s - 4)[0] != len(m.group(0)):
            continue
        sid, _flags = struct.unpack_from("<II", data, s - 12)
        if sid >> 24 == 0x20:
            ids[sid] = m.group(0).decode()
    wavs = {}
    for path in set(ids.values()):
        here = Path(game_dir)
        for part in path.split("/"):
            hit = next((e for e in here.iterdir() if e.name.lower() == part.lower()), None) if here.is_dir() else None
            here = hit if hit else here / part
        if here.is_file():
            wavs[path] = here.read_bytes()
    return ids, wavs


def wav_seconds(blob):
    with wave.open(io.BytesIO(blob)) as w:
        return w.getnframes() / w.getframerate()


# group -> description (from how world_tutorial.cpp plays them)
def describe(name):
    n = name.removesuffix(".wav")
    m = re.fullmatch(r"tod_l(\d)([rk])_(\d+|m)_(\d+)(?:_\d+)?", n)
    if m:
        lesson, kind, part, line = m.group(1), m.group(2), m.group(3), m.group(4)
        names = {"1": "Lesson 1 (Basic Tutorial: The Road to Touch-Typing, Left/Right Hand Finger Training, Shift Special Keys)",
                 "2": "Lesson 2 (key positions)", "3": "Lesson 3", "4": "Lesson 4"}
        base = names.get(lesson, f"Lesson {lesson}")
        if part == "m":
            return f"{base}: instructor comment on the lesson's menu / entry screen, line {int(line)} (spoken when the lesson menu or an item is entered)"
        if kind == "k":
            return f"{base}: key-practice instruction, part {part}, line {int(line)}"
        return f"{base}: lecture part {part}, line {int(line)}, spoken during the laptop demonstration while the text sprites appear"
    m = re.fullmatch(r"tod_res(\d)_(bad|good|normal|other)_(\d+)", n)
    if m:
        what = {"bad": "poor result", "good": "good result", "normal": "average result", "other": "result"}[m.group(2)]
        return f"Result screen after a lesson ({'praise for the typed answers' if m.group(1) == '1' else 'other'}): comment for a {what}, variant {int(m.group(3))}"
    m = re.fullmatch(r"tod_res2_(\d+)", n)
    if m:
        return f"Result / report screen comment (variant {int(m.group(1))}), spoken when the grade is shown"
    m = re.fullmatch(r"tod_h_(\d+)", n)
    if m:
        return (f"Instructor comment {int(m.group(1))} outside the lectures: lesson-select prompts and nagging, retry / explain-again questions, "
                "comments after a lesson or test (pass, fail, supplementary drill, 'press Enter')")
    m = re.fullmatch(r"tod_w_(\d+)", n)
    if m:
        return (f"Key name {int(m.group(1))}: the instructor speaks the name of a key (letters A-Z are w_001-w_026, then symbols and digits) while key "
                "practice highlights it on the on-screen keyboard. Translate to how the key is called in the target language (letters: spoken letter name)")
    if n.startswith("tod_gd"):
        return "Disc warning ('this disc is for the Dreamcast only'): only spoken if the intro plays it, normally unused"
    return "Tutorial instructor line"


def transcribe_all(wavs, model_name):
    from faster_whisper import WhisperModel
    import numpy as np
    model = WhisperModel(model_name, device="cuda", compute_type="float16")
    out = {}
    for i, (path, blob) in enumerate(sorted(wavs.items())):
        with wave.open(io.BytesIO(blob)) as w:
            ch, rate, width = w.getnchannels(), w.getframerate(), w.getsampwidth()
            raw = w.readframes(w.getnframes())
        if width != 2: continue
        a = np.frombuffer(raw, dtype="<i2").astype(np.float32) / 32768.0
        if ch > 1: a = a.reshape(-1, ch).mean(axis=1)
        if rate != 16000:  # linear resampling is enough for speech recognition
            a = np.interp(np.arange(int(len(a) * 16000 / rate)) * rate / 16000, np.arange(len(a)), a).astype(np.float32)
        segs, _ = model.transcribe(a, language="en", beam_size=5, vad_filter=False)
        out[path] = " ".join(s.text.strip() for s in segs).strip()
        print(f"[{i + 1}/{len(wavs)}] {path.split('/')[-1]}: {out[path]}", flush=True)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("bank"); ap.add_argument("json")
    ap.add_argument("--game", required=True, help="the TOD install folder (holds sound/voice/...)")
    ap.add_argument("--language", default="de")
    ap.add_argument("--model", default="medium")
    ap.add_argument("--no-transcribe", action="store_true")
    ap.add_argument("--export-wavs", help="also write the original WAVs to this directory (input for the voice cloning reference)")
    args = ap.parse_args()

    ids, wavs = read_bank_voices(args.bank, args.game)
    print(f"{len(ids)} instructor ids, {len(wavs)} payloads", file=sys.stderr)
    target = Path(args.json)
    old = json.loads(target.read_text(encoding="utf-8")) if target.exists() else []
    by_key = {(r["id"], r["language"]): r for r in old}
    english_of = {r["id"]: r["english"] for r in old if r.get("english")}   # another language's row already has the English text

    need = {p: wavs[p] for sid, p in ids.items()
            if p in wavs and not (by_key.get((f"0x{sid:08x}", args.language)) or {}).get("english")
            and f"0x{sid:08x}" not in english_of}
    texts = {} if args.no_transcribe or not need else transcribe_all(need, args.model)

    rows = []
    for sid in sorted(ids):
        path = ids[sid]
        key = (f"0x{sid:08x}", args.language)
        r = by_key.get(key, {})
        file = path.removeprefix("sound/")
        rows.append({
            "id": key[0],
            "file": file,
            "english": r.get("english") or english_of.get(key[0]) or texts.get(path, ""),
            "language": args.language,
            "translation": r.get("translation", PLACEHOLDER),
            "description": r.get("description") or describe(file.split("/")[-1]),
            "seconds": round(wav_seconds(wavs[path]), 2) if path in wavs else r.get("seconds", 0),
        })
    target.write_text(json.dumps(rows, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    if args.export_wavs:
        for path, blob in wavs.items():
            dst = Path(args.export_wavs) / path.removeprefix("sound/")
            dst.parent.mkdir(parents=True, exist_ok=True); dst.write_bytes(blob)
    print(f"wrote {len(rows)} rows to {target}", file=sys.stderr)


if __name__ == "__main__":
    main()
