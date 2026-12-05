#!/usr/bin/env python3
"""Prepared word clips for voice_synth.py: a hand-made recording of one word that replaces that word in a synthesized line.

Some words cannot be coaxed out of the speech synthesizer (the German colour "orange" is read like the fruit, with a spoken final e). A
recording of the right pronunciation, made once and kept as a short WAV, is cut into every line that contains the word:

  lang/voice-pronunciations.json   {"de": {"orange": {"clip": "voice-clips/orange.wav"}}}
  lang/de/voice-clips/orange.wav   the word alone, in the instructor's voice, any sample rate, mono

`clip` is relative to lang/LANG/ (next to the pronunciation file's directory). An entry may also carry `respell`: the text handed to Piper instead of the word
(its audio is replaced anyway, so this only helps the sentence melody and the transcription check). Plain string entries (respellings / /IPA/) work as before.

How a line is patched (apply_clips): the finished take is transcribed with word timestamps (faster-whisper); every occurrence of the word is found, the
boundaries are moved to the quietest point just before the word and the first quiet point after it (the timestamps are off by up to ~50 ms, the
end of a word fades into the pause), the clip's loudness is matched to the voiced speech of the line, and it is cross-faded in (15 ms). A word that
Whisper does not find is reported and left as synthesized. Check the result by ear: the join points are printed.

  python3 -I tools/voice_clips.py --selftest      checks the splicing on synthetic audio (numpy only)
"""
import hashlib, re, sys
from pathlib import Path

import numpy as np

FADE = 0.015            # s, cross-fade at both joins
QUIET = 0.12            # a point is "quiet" below this share of the line's median voiced level


def squash(text):
    return re.sub(r"[\W_]+", "", text.lower())


def clip_entries(pron):
    """{word: spec dict} of the pronunciation entries that carry a clip"""
    return {w: v for w, v in pron.items() if isinstance(v, dict) and v.get("clip")}


def clip_file(spec, pron_file, language):
    return Path(pron_file).resolve().parent / language / spec["clip"]


def clip_words_in(text, pron):
    """the clip words that occur in `text`, with their number of occurrences"""
    found = {}
    for word in clip_entries(pron):
        n = len(re.findall(rf"\b{re.escape(word)}\b", text))
        if n:
            found[word] = n
    return found


def clip_stamp(text, pron, pron_file, language):
    """what the manifest must remember: changing a clip (or its respelling) redoes the lines that use it"""
    out = []
    for word in sorted(clip_words_in(text, pron)):
        spec = pron[word]
        path = clip_file(spec, pron_file, language)
        if not path.is_file():
            sys.exit(f"clip for '{word}' not found: {path}")
        out += [word, hashlib.sha256(path.read_bytes()).hexdigest()[:16], spec.get("respell", "")]
    return out


def _frames(x, sr, ms=20):
    n = int(sr * ms / 1000)
    return np.sqrt((np.lib.stride_tricks.sliding_window_view(x, n)[:: n // 2] ** 2).mean(1)) if len(x) >= n else np.zeros(1)


def voiced_level(x, sr):
    r = _frames(x, sr)
    loud = r[r > 0.25 * r.max()]
    return float(np.median(loud)) if len(loud) else float(r.max())


def _rms(x, a, n):
    return float(np.sqrt((x[max(a, 0):a + n] ** 2).mean() + 1e-12))


def quietest(x, sr, a, b):
    """sample index of the quietest 10 ms window between a and b seconds"""
    n = int(.01 * sr)
    lo, hi = max(int(a * sr), 0), min(int(b * sr), len(x) - n)
    if hi <= lo:
        return max(min(lo, len(x) - 1), 0)
    pos = range(lo, hi, max(n // 2, 1))
    return min(pos, key=lambda i: _rms(x, i, n)) + n // 2


def first_quiet(x, sr, a, b, level):
    """sample index of the first window between a and b seconds quieter than QUIET * level; the quietest one when none is"""
    n = int(.01 * sr)
    lo, hi = max(int(a * sr), 0), min(int(b * sr), len(x) - n)
    for i in range(lo, hi, max(n // 2, 1)):
        if _rms(x, i, n) < QUIET * level:
            return i + n // 2
    return quietest(x, sr, a, b)


def load_clip(path, sr):
    import torchaudio
    wav, csr = torchaudio.load(str(path))
    wav = wav.mean(0, keepdim=True)
    if csr != sr:
        wav = torchaudio.functional.resample(wav, csr, sr)
    return wav[0].numpy().astype(np.float64)


def splice(x, sr, clip, start, end):
    """x with the part around the word (Whisper's start / end in seconds) replaced by clip; returns the new samples and the join points in seconds"""
    level = voiced_level(x, sr)
    i0 = quietest(x, sr, start - 0.10, start + 0.06)
    i1 = first_quiet(x, sr, end - 0.05, end + 0.30, level)
    if i1 <= i0:
        i1 = min(i0 + int((end - start) * sr), len(x))
    clip = clip * (level / max(voiced_level(clip, sr), 1e-9))
    fade = min(int(FADE * sr), len(clip) // 4)
    ramp = np.linspace(0, 1, fade)
    clip = clip.copy()
    clip[:fade] *= ramp
    clip[-fade:] *= ramp[::-1]
    out = np.concatenate([x[:i0], clip, x[i1:]])
    return np.clip(out, -1, 1), (i0 / sr, i1 / sr)


def apply_clips(wav, sr, text, pron, pron_file, language, words_of):
    """wav: torch tensor [1, T] at sr. words_of(samples_16k_numpy) -> [(word, start, end), ...] (faster-whisper word timestamps).
    Returns the patched tensor (the same tensor when the line has no clip word)."""
    wanted = clip_words_in(text, pron)
    if not wanted:
        return wav
    import torch, torchaudio
    x = wav.mean(0).numpy().astype(np.float64)
    for word, count in wanted.items():
        clip = load_clip(clip_file(pron[word], pron_file, language), sr)
        x16 = torchaudio.functional.resample(torch.from_numpy(x).float().unsqueeze(0), sr, 16000)[0].numpy()
        hits = [(s, e) for w, s, e in words_of(np.ascontiguousarray(x16)) if squash(w) == squash(word)]
        if len(hits) < count:
            print(f"    clip '{word}': {len(hits)} of {count} occurrences found in the take; ", end="")
            print("not spliced" if not hits else f"splicing {len(hits)}", flush=True)
        for s, e in reversed(hits[:count]):          # last first: the earlier timestamps stay valid
            x, (j0, j1) = splice(x, sr, clip, s, e)
            print(f"    clip '{word}': replaced {j0:.2f}-{j1:.2f} s by {len(clip) / sr:.2f} s", flush=True)
    return torch.from_numpy(x).float().unsqueeze(0)


def _selftest():
    sr = 22050
    t = np.arange(int(sr * 3.0)) / sr
    tone = lambda f, a, b: ((t >= a) & (t < b)) * np.sin(2 * np.pi * f * t) * 0.3
    line = tone(200, 0.2, 0.8) + tone(300, 1.0, 1.6) + tone(250, 2.0, 2.6)   # three "words", pauses between
    clip = np.sin(2 * np.pi * 400 * np.arange(int(sr * 1.0)) / sr) * 0.5
    out, (j0, j1) = splice(line, sr, clip, 1.0, 1.6)       # the middle word
    assert 0.8 <= j0 <= 1.05 and 1.55 <= j1 <= 1.95, (j0, j1)
    assert abs(len(out) - (len(line) - (int(j1 * sr) - int(j0 * sr)) + len(clip))) <= 2
    mid = out[int(j0 * sr) + 2000:int(j0 * sr) + len(clip) - 2000]
    assert abs(np.sqrt((mid ** 2).mean()) - voiced_level(line, sr)) < 0.05      # level matched to the line's voiced speech
    assert np.abs(out[:int(0.7 * sr)] - line[:int(0.7 * sr)]).max() < 1e-9      # the words before are untouched
    assert squash("Zehn-Finger!") == "zehnfinger"
    print("selftest ok: joins at %.2f / %.2f s" % (j0, j1))


if __name__ == "__main__":
    if "--selftest" in sys.argv:
        _selftest()
    else:
        print(__doc__)
