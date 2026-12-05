#!/usr/bin/env python3
"""Match the long-term spectrum (the "colour") of synthesized voice lines to the original recordings.

Voice conversion reproduces pitch and vocal-tract timbre but often not the recording chain of the original (a thin, tinny microphone, a
band-limited channel). This measures the average spectrum of the speech frames of the original recordings and of the synthesized lines,
and filters the synthesized lines with the smoothed ratio, so that on average both have the same spectral balance.

  python3 -I tools/voice_eqmatch.py ORIGINALS_DIR SYNTH_DIR OUT_DIR [--max-db 12] [--smooth 0.33] [--curve curve.json]

Both directories are searched for *.wav (PCM 16/24/32-bit or float, mono or stereo). Only numpy is needed.
OUT_DIR gets the filtered copies under the same relative paths (16-bit PCM, level kept). --curve writes the gain curve (Hz, dB) so it can be inspected.
"""
import argparse, json, sys, wave
from pathlib import Path
import numpy as np

NFFT = 2048


def read_wav(path):
    """-> (mono float samples, sample rate, channels); PCM 16/24/32-bit or IEEE float 32/64-bit"""
    import struct
    data = Path(path).read_bytes()
    pos, fmt, raw = 12, None, None
    while pos + 8 <= len(data):
        tag, size = data[pos:pos + 4], struct.unpack_from("<I", data, pos + 4)[0]
        if tag == b"fmt ":
            fmt = struct.unpack_from("<HHIIHH", data, pos + 8)
        elif tag == b"data":
            raw = data[pos + 8:pos + 8 + size]
        pos += 8 + size + (size & 1)
    if fmt is None or raw is None:
        raise ValueError(f"{path}: not a WAV file")
    tag, ch, sr, _, _, bits = fmt
    raw = raw[: len(raw) // (bits // 8) * (bits // 8)]        # a truncated last sample is dropped
    if tag == 3:
        x = np.frombuffer(raw, "<f4" if bits == 32 else "<f8").astype(np.float64)
    elif tag in (1, 0xFFFE) and bits == 16:
        x = np.frombuffer(raw, "<i2").astype(np.float64) / 32768
    elif tag in (1, 0xFFFE) and bits == 32:
        x = np.frombuffer(raw, "<i4").astype(np.float64) / 2**31
    elif tag in (1, 0xFFFE) and bits == 24:
        b3 = np.frombuffer(raw, np.uint8)[: len(raw) // 3 * 3].reshape(-1, 3).astype(np.int32)
        x = (((b3[:, 0] | (b3[:, 1] << 8) | (b3[:, 2] << 16)) << 8) >> 8) / 2**23
    else:
        raise ValueError(f"{path}: unsupported WAV format {tag}/{bits} bit")
    x = x[: len(x) // ch * ch]
    return x.reshape(-1, ch).mean(1), sr, ch


def write_wav(path, x, sr, ch=1):
    path.parent.mkdir(parents=True, exist_ok=True)
    pcm = np.clip(np.round(np.asarray(x) * 32767), -32768, 32767).astype("<i2")
    if ch > 1:
        pcm = np.repeat(pcm[:, None], ch, 1)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(ch); w.setsampwidth(2); w.setframerate(sr)
        w.writeframes(pcm.tobytes())


def ltas(files, sr_to=22050):
    """average power spectrum of the loud frames of all files, on a fixed frequency axis (0..sr_to/2)"""
    acc, cnt = np.zeros(NFFT // 2 + 1), 0
    win = np.hanning(NFFT)
    freqs = np.fft.rfftfreq(NFFT, 1 / sr_to)
    for f in files:
        x, sr, _ = read_wav(f)
        if sr != sr_to:                                   # linear resampling is enough for a spectral balance
            t = np.arange(int(len(x) * sr_to / sr)) * sr / sr_to
            x = np.interp(t, np.arange(len(x)), x)
        if len(x) < NFFT:
            continue
        frames = np.lib.stride_tricks.sliding_window_view(x, NFFT)[:: NFFT // 2]
        energy = (frames ** 2).mean(1)
        loud = frames[energy > 0.25 * np.median(energy[energy > 1e-9])] if (energy > 1e-9).any() else frames[:0]
        if len(loud):
            acc += (np.abs(np.fft.rfft(loud * win, axis=1)) ** 2).sum(0)
            cnt += len(loud)
    return freqs, acc / max(cnt, 1)


def smooth_octave(freqs, power, width):
    """smooth a power spectrum over `width` octaves (log-frequency moving average)"""
    out = np.empty_like(power)
    for i, f in enumerate(freqs):
        if f < 50:
            out[i] = power[i]
            continue
        sel = (freqs >= f * 2 ** (-width / 2)) & (freqs <= f * 2 ** (width / 2))
        out[i] = power[sel].mean()
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("originals"); ap.add_argument("synth"); ap.add_argument("out")
    ap.add_argument("--max-db", type=float, default=12, help="limit of the correction in either direction (default 12 dB)")
    ap.add_argument("--smooth", type=float, default=0.33, help="smoothing width in octaves (default 1/3)")
    ap.add_argument("--curve", help="write the gain curve as JSON")
    ap.add_argument("--strength", type=float, default=1.0, help="0..1, share of the correction applied (default 1)")
    a = ap.parse_args()
    orig = sorted(Path(a.originals).rglob("*.wav")); synth = sorted(Path(a.synth).rglob("*.wav"))
    if not orig or not synth:
        sys.exit("no WAV files found")
    fq, p_orig = ltas(orig); _, p_syn = ltas(synth)
    p_orig, p_syn = smooth_octave(fq, p_orig, a.smooth), smooth_octave(fq, p_syn, a.smooth)
    gain_db = 10 * np.log10((p_orig + 1e-12) / (p_syn + 1e-12))
    gain_db -= np.interp(1000, fq, gain_db)               # keep the level around 1 kHz
    gain_db = np.clip(gain_db * a.strength, -a.max_db, a.max_db)
    if a.curve:
        Path(a.curve).write_text(json.dumps({"hz": fq[::8].round(1).tolist(), "db": gain_db[::8].round(2).tolist()}))
    for lo, hi in ((100, 300), (300, 1000), (1000, 3000), (3000, 6000), (6000, 11000)):
        sel = (fq >= lo) & (fq < hi)
        print(f"{lo:>5}-{hi:<5} Hz: {gain_db[sel].mean():+5.1f} dB")
    for f in synth:
        x, sr, ch = read_wav(f)
        spec = np.fft.rfft(x, n=len(x))
        g = 10 ** (np.interp(np.fft.rfftfreq(len(x), 1 / sr), fq, gain_db) / 20)
        y = np.fft.irfft(spec * g, n=len(x))
        peak = np.abs(y).max()
        if peak > 0.99:
            y *= 0.99 / peak
        write_wav(Path(a.out) / f.relative_to(a.synth), y, sr, ch)
    print(f"{len(synth)} files written to {a.out}")


if __name__ == "__main__":
    main()
