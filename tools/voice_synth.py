#!/usr/bin/env python3
"""Synthesize the translated voice lines with the instructor's own voice (zero-shot cloning, Chatterbox Multilingual).

  voice_synth.py lang/voice-lines.json WORK_DIR --language de --reference ORIGINAL.wav [--only tod_l1r_1_001] [--force]

Reads the catalogue (tools/voice_catalog.py), takes every row of --language whose `translation` is not the placeholder "TODO" / empty, and
writes WORK_DIR/LANG/<file of the row> (24 kHz mono WAV, raw model output; tools/voice_pack.py makes the game's format from it).
Two routes (--mode):
  clone  Chatterbox Multilingual speaks the translation with the reference voice (zero-shot). Timbre is good, the accent is the English one.
  vc     Two stages: a native-speaker Piper voice (--piper-model, e.g. de_DE-thorsten-high.onnx) speaks the translation, then Chatterbox
         voice conversion changes only the timbre to the reference. The accent stays that of the Piper voice. Piper (and Whisper for --takes)
         are installed with `pip install piper-tts faster-whisper jiwer "av<16"`; Piper voices come from huggingface.co/rhasspy/piper-voices.
--takes N renders every line N times, transcribes each result back with faster-whisper and keeps the take closest to the translation
(character error rate; stops early at 0). Piper's sampling is random, so takes differ; the kept file is the reproducible result.
--pronunciations FILE (default lang/voice-pronunciations.json) maps words the Piper stage gets wrong to a respelling ("Zehn-Finger-Schreiben")
or to IPA phonemes written /tastatˈuːɐ/; only the text given to Piper changes, the catalogue keeps normal spelling. An entry
{"clip": "voice-clips/orange.wav"} instead cuts a prepared recording of that word into the finished take (tools/voice_clips.py).

--mark-pause S (default 0.15): extra silence where a pronunciation entry contains "|" (e.g. "das Komma,|"; "|75" = 75 ms); Piper's own comma gap is fixed at ~0.25 s.
--sentence-pause S (default 0.5) is the silence between the sentences of a line in vc mode (Piper's own gap is only ~0.2 s).

A line is only synthesized again when its translation, the reference clip or the settings changed (WORK_DIR/LANG/manifest.json).

Runs on a CUDA machine, in a venv with `pip install chatterbox-tts` (see docs/VOICE-TRANSLATION.md). Chatterbox Multilingual speaks
23 languages; --language is the ISO 639-1 code of the catalogue row. The reference clip is 5-15 s of clean speech of the voice to clone:
use a long, quiet original line (voice_catalog.py --export-wavs writes them all).
"""
import argparse, hashlib, json, re, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from voice_clips import apply_clips, clip_entries, clip_stamp, clip_words_in

PLACEHOLDER = "TODO"


def spoken_text(text, pron):
    """The text handed to Piper: words from the pronunciation file replaced by a respelling or by /IPA/ phonemes."""
    import re
    for word, spoken in pron.items():
        if isinstance(spoken, dict):          # {"clip": ..., "respell": ...}: the clip replaces the audio, the respelling (optional) only shapes the take
            spoken = spoken.get("respell")
            if not spoken:
                continue
        spoken = f"[[ {spoken[1:-1]} ]]" if len(spoken) > 2 and spoken[0] == spoken[-1] == "/" else spoken
        text = re.sub(rf"(?<!\w){re.escape(word)}(?!\w)", lambda m: spoken, text)   # not \b: a key may end in punctuation ("müssen,")
    # espeak drops punctuation right behind a [[ IPA ]] block and the next word runs on ("...zyːsˈteːeːmfˈals"); a newline keeps it
    return re.sub(r"(\]\])\s*([.!?,;:])[ \t]+", r"\1\2\n", text)


def squash(text):
    """Letters only, lower case: compares a translation with its transcription regardless of spacing, hyphens and punctuation."""
    import re
    return re.sub(r"[\W_]+", "", text.lower())


def resample16k(wav, sr):
    import torchaudio
    return torchaudio.functional.resample(wav.mean(0), sr, 16000).numpy()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("catalogue"); ap.add_argument("work")
    ap.add_argument("--language", required=True)
    ap.add_argument("--reference", required=True, help="WAV of the voice to clone")
    ap.add_argument("--only", help="substring of the file name: synthesize just those lines (try a few before the whole set)")
    ap.add_argument("--force", action="store_true", help="ignore the manifest, synthesize everything again")
    ap.add_argument("--exaggeration", type=float, default=0.5, help="emotion/intensity, 0.25-2 (default 0.5)")
    ap.add_argument("--cfg-weight", type=float, default=0.5, help="lower = slower, more deliberate pacing (default 0.5)")
    ap.add_argument("--seed", type=int, default=1234)
    ap.add_argument("--mode", choices=("clone", "vc"), default="clone")
    ap.add_argument("--piper-model", help="vc mode: Piper .onnx voice (its .onnx.json must sit next to it)")
    ap.add_argument("--vc-backend", choices=("chatterbox", "seedvc"), default="chatterbox",
                    help="vc mode: the voice conversion stage; seedvc needs --seedvc-dir/-checkpoint/-config (a fine-tune of the speaker, see docs/VOICE-TRANSLATION.md)")
    ap.add_argument("--seedvc-dir", help="checkout of github.com/Plachtaa/seed-vc")
    ap.add_argument("--seedvc-checkpoint", help="fine-tuned DiT_epoch_*.pth")
    ap.add_argument("--seedvc-config", help="the config.yml saved next to that checkpoint")
    ap.add_argument("--seedvc-steps", type=int, default=30, help="diffusion steps (default 30)")
    ap.add_argument("--seedvc-cfg-rate", type=float, default=0.7)
    ap.add_argument("--pronunciations", default=str(Path(__file__).resolve().parent.parent / "lang" / "voice-pronunciations.json"))
    ap.add_argument("--takes", type=int, default=1, help="renders per line; the one closest to the translation (Whisper back-transcription) is kept")
    ap.add_argument("--sentence-pause", type=float, default=0.5,
                    help="vc mode: seconds of silence Piper's sentence chunks are joined with (default 0.5); Piper itself leaves only ~0.2 s, "
                         "so sentences ran together. Not part of the manifest stamp: lines rendered earlier stay as they are until --force or an edit")
    ap.add_argument("--mark-pause", type=float, default=0.15,
                    help="vc mode: seconds of silence at a | in a pronunciation entry (\"das Komma,|\"); Piper's own comma pause is fixed at ~0.25 s (default 0.15)")
    ap.add_argument("--check-model", default="small", help="faster-whisper model for --takes (default small)")
    args = ap.parse_args()

    rows = [r for r in json.loads(Path(args.catalogue).read_text(encoding="utf-8"))
            if r["language"] == args.language and r["translation"].strip() not in ("", PLACEHOLDER)
            and (not args.only or args.only in r["file"])]
    out_dir = Path(args.work) / args.language
    out_dir.mkdir(parents=True, exist_ok=True)
    manifest_path = out_dir / "manifest.json"
    manifest = json.loads(manifest_path.read_text()) if manifest_path.exists() else {}
    ref_hash = hashlib.sha256(Path(args.reference).read_bytes()).hexdigest()[:16]

    if args.mode == "vc" and not args.piper_model:
        ap.error("--mode vc needs --piper-model")
    if args.vc_backend == "seedvc" and not (args.seedvc_dir and args.seedvc_checkpoint and args.seedvc_config):
        ap.error("--vc-backend seedvc needs --seedvc-dir, --seedvc-checkpoint and --seedvc-config")
    pron = {}
    if args.mode == "vc" and Path(args.pronunciations).is_file():
        pron = json.loads(Path(args.pronunciations).read_text(encoding="utf-8")).get(args.language, {})
    piper_name = Path(args.piper_model).name if args.piper_model else ""

    def stamp(r):
        key = [r["translation"], ref_hash, args.exaggeration, args.cfg_weight, args.seed]
        if args.mode == "vc":
            key += ["vc", piper_name, args.takes, spoken_text(r["translation"], pron)]
            key += clip_stamp(r["translation"], pron, args.pronunciations, args.language)
            if args.vc_backend == "seedvc":
                key += ["seedvc", Path(args.seedvc_checkpoint).name, args.seedvc_steps, args.seedvc_cfg_rate]
        elif args.takes > 1:
            key += ["clone-takes", args.takes]
        return hashlib.sha256(json.dumps(key).encode()).hexdigest()

    todo = [r for r in rows if args.force or manifest.get(r["file"]) != stamp(r) or not (out_dir / r["file"]).is_file()]
    print(f"{len(rows)} translated lines, {len(todo)} to synthesize", file=sys.stderr)
    if not todo:
        return

    import torch, torchaudio
    checker = None
    if args.takes > 1 or any(clip_words_in(r["translation"], pron) for r in todo):
        from faster_whisper import WhisperModel
        checker = WhisperModel(args.check_model, device="cuda", compute_type="float16")
    if args.mode == "vc":
        import tempfile, wave
        from piper import PiperVoice
        piper = PiperVoice.load(args.piper_model)
        if args.vc_backend == "seedvc":
            sys.path.insert(0, str(Path(__file__).resolve().parent))
            from voice_seedvc import SeedVCConverter
            model = SeedVCConverter(args.seedvc_dir, args.seedvc_checkpoint, args.seedvc_config, args.reference,
                                    args.seedvc_steps, args.seedvc_cfg_rate)
        else:
            from chatterbox.vc import ChatterboxVC
            model = ChatterboxVC.from_pretrained("cuda")
        tmp = Path(tempfile.mkdtemp(prefix="voice_synth_"))

        def render(r, take):
            src = tmp / "src.wav"
            with wave.open(str(src), "wb") as w:      # one chunk per sentence; join them with a real pause
                w.setnchannels(1); w.setsampwidth(2)
                n = 0
                bits = re.split(r"\|(\d*)", spoken_text(r["translation"], pron))     # text, ms, text, ms, ...: "|" or "|75" = longer pause
                for k in range(0, len(bits), 2):
                    mark = int(bits[k - 1]) / 1000 if k and bits[k - 1] else args.mark_pause
                    for j, chunk in enumerate(piper.synthesize(bits[k])):
                        if n == 0:
                            w.setframerate(chunk.sample_rate)
                        else:
                            w.writeframes(bytes(2 * int((mark if (j == 0 and k) else args.sentence_pause) * chunk.sample_rate)))
                        w.writeframes(chunk.audio_int16_bytes)
                        n += 1
            if args.vc_backend == "seedvc":
                return model.generate(src).cpu()
            return model.generate(str(src), target_voice_path=args.reference).cpu()
    else:
        from chatterbox.mtl_tts import ChatterboxMultilingualTTS
        model = ChatterboxMultilingualTTS.from_pretrained(device="cuda")

        def render(r, take):
            torch.manual_seed(args.seed + take)
            return model.generate(r["translation"], language_id=args.language, audio_prompt_path=args.reference,
                                  exaggeration=args.exaggeration, cfg_weight=args.cfg_weight).cpu()

    def error_rate(wav, reference_text):
        import jiwer, numpy as np
        segs, _ = checker.transcribe(np.ascontiguousarray(resample16k(wav, model.sr)), language=args.language, beam_size=5)
        return jiwer.cer(squash(reference_text), squash(" ".join(x.text for x in segs)))

    for i, r in enumerate(todo, 1):
        t0 = time.time()
        best, best_err = None, 9.9
        for take in range(args.takes):
            wav = render(r, take)
            if checker is None:
                best = wav
                break
            err = error_rate(wav, r["translation"])
            print(f"    take {take + 1}/{args.takes}: error {err:.2f}", flush=True)
            if err < best_err:
                best, best_err = wav, err
            if err == 0:
                break
        wav = best
        if clip_entries(pron) and clip_words_in(r["translation"], pron):
            def words_of(samples):
                segs, _ = checker.transcribe(samples, language=args.language, beam_size=5, word_timestamps=True)
                return [(w.word, w.start, w.end) for sg in segs for w in sg.words]
            wav = apply_clips(wav, model.sr, r["translation"], pron, args.pronunciations, args.language, words_of)
        dst = out_dir / r["file"]
        dst.parent.mkdir(parents=True, exist_ok=True)
        torchaudio.save(str(dst), wav, model.sr)
        manifest[r["file"]] = stamp(r)
        manifest_path.write_text(json.dumps(manifest, indent=1))
        print(f"[{i}/{len(todo)}] {r['file']} {wav.shape[-1] / model.sr:.1f}s (original {r.get('seconds', 0)}s) in {time.time() - t0:.1f}s", flush=True)


if __name__ == "__main__":
    main()
