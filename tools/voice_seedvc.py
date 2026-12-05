#!/usr/bin/env python3
"""Voice conversion with a (fine-tuned) Seed-VC checkpoint, used by `voice_synth.py --vc-backend seedvc`.

Seed-VC (https://github.com/Plachtaa/seed-vc, GPL-3.0) is not bundled: pass the directory of a checkout. Its own `inference.py` does the
conversion; this module only imports it, loads the models once and calls its `main()` per file, so none of its code is copied here.

  conv = SeedVCConverter(SEEDVC_DIR, "ft_model.pth", "config.yml", "reference.wav")
  wav = conv.generate("source.wav")        # torch tensor [1, samples] at conv.sr (22050 for the xlsr_tiny presets)

Needs the Seed-VC requirements (torch, transformers, librosa, munch, einops, descript-audio-codec, hydra-core ...) in the running Python.
"""
import argparse, os, sys, tempfile
from pathlib import Path


class SeedVCConverter:
    def __init__(self, seedvc_dir, checkpoint, config, reference, steps=30, cfg_rate=0.7, device="cuda"):
        self.dir = Path(seedvc_dir).resolve()
        self.reference = str(Path(reference).resolve())
        self.checkpoint = str(Path(checkpoint).resolve())
        self.config = str(Path(config).resolve())
        self.steps, self.cfg_rate = steps, cfg_rate
        self.out = Path(tempfile.mkdtemp(prefix="voice_seedvc_"))
        cwd = os.getcwd()
        os.chdir(self.dir)                      # inference.py loads configs/ and the vocoder relative to its own checkout
        sys.path.insert(0, str(self.dir))
        import inference
        self.inference = inference
        self.args = argparse.Namespace(source="", target=self.reference, output=str(self.out), diffusion_steps=steps,
                                       length_adjust=1.0, inference_cfg_rate=cfg_rate, f0_condition=False, auto_f0_adjust=False,
                                       semi_tone_shift=0, checkpoint=self.checkpoint, config=self.config, fp16=True)
        try:
            models = inference.load_models(self.args)
        finally:
            os.chdir(cwd)
        inference.load_models = lambda _args: models      # main() would reload everything for every file otherwise
        self.sr = models[-1]["sampling_rate"]

    def generate(self, source_wav):
        import contextlib, io, torchaudio
        for old in self.out.glob("*.wav"):
            old.unlink()
        self.args.source = str(source_wav)
        with contextlib.redirect_stdout(io.StringIO()):
            self.inference.main(self.args)
        (path,) = self.out.glob("*.wav")
        wav, sr = torchaudio.load(str(path))
        assert sr == self.sr, (sr, self.sr)
        return wav


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description="convert WAV files to the voice of a Seed-VC fine-tune")
    ap.add_argument("seedvc_dir"); ap.add_argument("checkpoint"); ap.add_argument("config"); ap.add_argument("reference")
    ap.add_argument("sources", nargs="+"); ap.add_argument("--out", default="converted")
    ap.add_argument("--steps", type=int, default=30); ap.add_argument("--cfg-rate", type=float, default=0.7)
    a = ap.parse_args()
    srcs = [str(Path(s).resolve()) for s in a.sources]
    out = Path(a.out).resolve(); out.mkdir(parents=True, exist_ok=True)
    conv = SeedVCConverter(a.seedvc_dir, a.checkpoint, a.config, a.reference, a.steps, a.cfg_rate)
    import torchaudio
    for s in srcs:
        torchaudio.save(str(out / Path(s).name), conv.generate(s), conv.sr)
        print(out / Path(s).name)
