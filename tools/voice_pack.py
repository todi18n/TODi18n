#!/usr/bin/env python3
"""Turn synthesized voice lines into the files the game plays (lang/LANG/voice/...).

  python3 -I tools/voice_pack.py lang/voice-lines.json WORK_DIR lang --language de [--originals DIR]

WORK_DIR holds the raw output of tools/voice_synth.py (WORK_DIR/LANG/<file of the row>). For every row of the catalogue that has such a
file this writes lang/LANG/voice/<path below "voice/">:

  * 22050 Hz, 16 bit PCM RIFF WAV (what the original lines are; the game's sound driver plays those),
  * the channel count of the original line (mono or stereo),
  * leading / trailing silence trimmed and a short fade, so the lesson's wait for the end of the line is not stretched,
  * loudness matched to the English original when --originals (a directory of the original WAVs, see voice_catalog.py --export-wavs)
    is given; otherwise normalised to -20 LUFS.

Needs ffmpeg on the PATH. The game picks the files up by name, nothing else has to be registered: a line without a file keeps the
English recording. Lines whose length differs from the English one simply make that lesson step shorter or longer.
"""
import argparse, json, re, subprocess, sys
from pathlib import Path


def run(cmd):
    return subprocess.run(cmd, check=True, capture_output=True, text=True)


def loudness(path):
    """Integrated loudness (LUFS) of a file, None if it cannot be measured."""
    r = subprocess.run(["ffmpeg", "-hide_banner", "-nostats", "-i", str(path), "-af", "ebur128=framelog=quiet", "-f", "null", "-"],
                       capture_output=True, text=True)
    m = re.findall(r"I:\s+(-?[\d.]+) LUFS", r.stderr)
    return float(m[-1]) if m else None


def channels(path):
    r = run(["ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries", "stream=channels", "-of", "csv=p=0", str(path)])
    return int(r.stdout.strip() or 1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("catalogue"); ap.add_argument("work"); ap.add_argument("lang_dir")
    ap.add_argument("--language", required=True)
    ap.add_argument("--originals", help="directory with the original English WAVs (same relative names as the catalogue's `file`)")
    args = ap.parse_args()

    rows = [r for r in json.loads(Path(args.catalogue).read_text(encoding="utf-8")) if r["language"] == args.language]
    done = 0
    for r in rows:
        src = Path(args.work) / args.language / r["file"]
        if not src.is_file():
            continue
        rel = r["file"].removeprefix("voice/")
        dst = Path(args.lang_dir) / args.language / "voice" / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        original = Path(args.originals) / r["file"] if args.originals else None
        ch = channels(original) if original and original.is_file() else 1
        target = (loudness(original) if original and original.is_file() else None)
        target = -20.0 if target is None else max(-30.0, min(-12.0, target))
        trim = "silenceremove=start_periods=1:start_threshold=-50dB:start_silence=0.05," \
               "areverse,silenceremove=start_periods=1:start_threshold=-50dB:start_silence=0.08,areverse"
        flt = f"{trim},loudnorm=I={target}:TP=-1.5:LRA=11,afade=t=in:d=0.005,areverse,afade=t=in:d=0.02,areverse"
        run(["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-i", str(src), "-af", flt,
             "-ar", "22050", "-ac", str(ch), "-sample_fmt", "s16", "-c:a", "pcm_s16le", str(dst)])
        done += 1
        print(f"{r['id']} {rel}", file=sys.stderr)
    print(f"{done} of {len(rows)} lines packed into {Path(args.lang_dir) / args.language / 'voice'}", file=sys.stderr)


if __name__ == "__main__":
    main()
