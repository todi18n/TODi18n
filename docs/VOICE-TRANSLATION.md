# Translating the tutorial voice (instructor lines)

The Typing-of-the-Dead tutorial, the lesson menus and the result screens are spoken by an instructor (James). Those ~256 recordings are
English. This pipeline lets anyone add a language: write the translations in one JSON file, synthesize them locally in the **same voice**
(zero-shot voice cloning from the original recordings), pack them, and the game plays them whenever that language is selected.
Lines you do not translate keep the English recording, so a language can be built up gradually.

```
 game/typing_reference.bank ──► voice_catalog.py ──► lang/voice-lines.json ──(you translate)──► voice_synth.py ──► voice_pack.py ──► lang/LANG/voice/*.wav
        (original recordings)    (transcribes, once)    english / language /      (GPU machine)        (22.05 kHz, trim, loudness)     (the game plays these)
                                                        translation / description
```

Only the **voice** is covered here. The on-screen text of the lessons is pre-rendered sprites of the original game and is not part of
this pipeline; word banks and letters of a language are `tools/import_typing_language.py` (see `lang/README.md`).

## 1. The catalogue: `lang/voice-lines.json`

A JSON array, one object per spoken line and target language:

```json
{
  "id": "0x20000061",
  "file": "voice/org/tod_l1r_1_001.wav",
  "english": "I'm sure that you already know that touch typing is a technique, whereby you type without looking at the keyboard.",
  "language": "de",
  "translation": "TODO",
  "description": "Lesson 1 (...): lecture part 1, line 1, spoken during the laptop demonstration while the text sprites appear",
  "seconds": 6.13
}
```

| Key | Meaning | Edit it? |
| --- | --- | --- |
| `english` | what the instructor says (transcribed with Whisper, then checked by hand) | fix transcription mistakes |
| `language` | ISO 639-1 code of the target language (`de`, `fr`, `es` ...). The code is also the folder name `lang/LANG/` | no |
| `translation` | the text to speak in that language; `TODO` means "not translated, keep English" | **yes: this is your job** |
| `description` | where the line is used: lesson, part, what is on screen | improve if you learn more |
| `id`, `file` | the game's sound id and the recording's name; the tools find the line again by them | no |
| `seconds` | length of the English recording, a hint for how long your sentence may be | no |

A file may hold several languages at once (the same `id` once per `language`); the tools process one `--language` at a time.

Writing translations:
- Translate for **speaking**, not reading. Spell out numbers, abbreviations and symbols the way they should sound.
- The `tod_w_*` lines are single words: letters A-Z (`w_001`-`w_026`, translate to the spoken letter name, e.g. `"Be"`, `"Zett"`), then punctuation
  and digits (`Doppelpunkt`, `Eins`, ...).
- Keep roughly the length of the English line (`seconds`). The lesson waits for the end of the voice line, so a longer recording makes
  that step longer; it does not break anything, but very long lines can talk over the next action of the demonstration.
- The lessons teach the English keyboard (F and J home keys, the key names on screen). Keep key names recognisable.

### Adding a language / refreshing the catalogue

```sh
# needs the install's game/typing_reference.bank and the whisper venv of the dictation setup (faster-whisper + CUDA libs)
~/.whisper-env/bin/python -I tools/voice_catalog.py game/typing_reference.bank lang/voice-lines.json --game game --language fr \
        --export-wavs /tmp/voice-ref/en
```

- A new `--language` adds a block of rows with `translation: "TODO"` (the English text of lines that already have one is reused, no second transcription).
- Re-running never overwrites a `translation`, `description` or `english` that exists; it only adds missing rows.
- `--export-wavs DIR` writes the original recordings (also used as the voice reference and for loudness matching below).
- `--no-transcribe` creates the rows without the GPU step (English stays empty); `--model large-v3` transcribes more accurately than the default `medium`.
- Whisper mishears spoken letters and symbols ("Hey!" for A); `voice_catalog.py` rows of `tod_w_*` were corrected by hand.

## 2. Synthesis: `tools/voice_synth.py` (needs a CUDA GPU)

Uses [Chatterbox Multilingual](https://github.com/resemble-ai/chatterbox) (MIT licence, 23 languages including German, French, Spanish, Italian,
Portuguese, Dutch, Polish, Turkish, Russian, Japanese, Korean, Chinese, Arabic ...) to speak `translation` in the voice of a reference recording.
No training is needed: the model clones timbre from a 5-15 s clip, also across languages.

One-time setup on the GPU machine (about 12 GB VRAM is enough; Python 3.11-3.13):

```sh
python3 -m venv ~/voice-env
~/voice-env/bin/pip install chatterbox-tts "setuptools<81"   # newer setuptools lack pkg_resources, which Chatterbox's watermarker needs
```

The first install downloads about 2 GB (torch + CUDA) and the first run downloads the model weights; later runs start in seconds. A venv is
all that is needed, nothing has to be installed system-wide.

Run (copy `lang/voice-lines.json` and the exported reference WAV over if the GPU machine is a different computer):

```sh
~/voice-env/bin/python tools/voice_synth.py lang/voice-lines.json work --language de \
        --reference /tmp/voice-ref/en/voice/org/tod_l1r_m_000.wav --only tod_l1r_1_00      # try a few lines first
~/voice-env/bin/python tools/voice_synth.py lang/voice-lines.json work --language de \
        --reference /tmp/voice-ref/en/voice/org/tod_l1r_m_000.wav                           # then everything translated
```

- Only rows with a real `translation` are synthesized, and only again when the text, the reference or the settings changed (`work/LANG/manifest.json`).
  Edit a translation, run again: that line alone is redone. `--force` redoes all.
- **The reference clip decides the voice.** `tod_l1r_m_000.wav` ("Hi, my name is James ...", 9.7 s) is clean and in the instructor's normal voice.
  A clip with background noise or shouting makes every line worse.
- `--exaggeration` (0.25-2, default 0.5) and `--cfg-weight` (default 0.5; lower = slower, steadier delivery) shape the delivery. `--seed` makes
  results repeatable; a bad take can be re-rolled with another seed.
- The result is a raw 24 kHz mono WAV in `work/LANG/voice/...`. Listen to it before packing (`mpv`, `aplay`). The cloning carries timbre well, an
  English accent a little; short single-word lines (letters) are the least reliable, regenerate or record those by hand if needed.
- **Check the takes by ear, or by machine:** transcribe the result back and compare it with `translation`, e.g. with faster-whisper
  (`language="de"`). In the first test a 20-word sentence came back word-perfect, while a 5-word line ("Der Weg zum Blindschreiben") was
  mispronounced; very short lines are the weak spot. Re-roll them with `--only NAME --seed N --force`, make the text a little longer, or record them yourself.
- Speed on an RTX 3060: about 4 s for a short line, about 30 s for a long one (the first line of a run also loads the model). All 256 lines are well under an hour.
- German is typically 30-50 % longer than the English original (`seconds` in the catalogue): the 6 s sentence above became 9.5 s. That is fine for
  the game (it waits for the voice), but keep it in mind for lines that accompany a short on-screen action.
### Route `--mode vc`: native German accent (recommended for German)

`clone` keeps the instructor's timbre but speaks German with an English accent. `--mode vc` first lets a native-speaker
[Piper](https://github.com/OHF-Voice/piper1-gpl) voice say the line (`de_DE-thorsten-high` from huggingface.co/rhasspy/piper-voices; download the `.onnx`
and `.onnx.json`), then Chatterbox voice conversion changes only the timbre to the reference clip:

```sh
~/voice-env/bin/pip install piper-tts faster-whisper jiwer "av<16"
export LD_LIBRARY_PATH=$(ls -d ~/voice-env/lib/python3.13/site-packages/nvidia/{cublas,cudnn,cuda_nvrtc}/lib | tr '\n' ':')   # for faster-whisper
~/voice-env/bin/python tools/voice_synth.py lang/voice-lines.json work --language de --reference REF.wav \
        --mode vc --piper-model de_DE-thorsten-high.onnx --takes 10
```

- `--takes N` renders each line N times, transcribes every result back (faster-whisper, `--check-model`, default `small`) and keeps the take with
  the lowest character error against the translation. Both stages are random: Piper sometimes says "Taschtatur", and the conversion stage garbles
  a word in roughly every second take. 8-10 takes fix most lines (about 70 s for a long line on an RTX 3060). Digits in the transcript ("10") count as errors, so
  the score of a line with a number never reaches 0; the ranking still works.
- `lang/voice-pronunciations.json` (`{"de": {"Tastatur": "/tastatˈuːɐ/", "Zehnfingerschreiben": "Zehn-Finger-Schreiben"}}`) changes what Piper is given for a
  word: a plain value is a respelling, `/.../` is IPA. The translation in the catalogue keeps normal spelling. Add words you hear wrong.
- Sentences are joined with `--sentence-pause` (default 0.5 s); Piper's own gap is only ~0.2 s. A full stop right after a `[[ IPA ]]` entry used to be
  dropped by espeak (the next sentence ran on); `spoken_text()` now puts a newline behind it. Lines rendered before this change keep the old pauses until redone.
- Conversion is not reproducible (Piper has no seed), so keep the chosen WAV; `--seed` only affects `clone` mode.

### Route `--vc-backend seedvc`: the conversion stage trained on the speaker (closest to James)

Chatterbox VC converts towards the timbre of one reference clip and loses details of the speaker (James has a faint tinny voice that
disappears). [Seed-VC](https://github.com/Plachtaa/seed-vc) (GPL-3.0, not bundled) can be **fine-tuned on the speaker's own recordings**, which keeps those
details. Piper still speaks the line and Whisper still picks the best take; only the conversion stage changes. Tested on an RTX 3060 12 GB.

```sh
# 1. training data: the original recordings (256 lines, 21 min, 22.05 kHz mono) of the install's bank
python3 -I tools/voice_catalog.py game/typing_reference.bank /tmp/scratch.json --game game --language de --no-transcribe --export-wavs data/en

# 2. environment (Python 3.13 works; Seed-VC's pinned versions do not, install them unpinned)
python3 -m venv sv-env
sv-env/bin/pip install torch==2.6.0 torchaudio==2.6.0 --index-url https://download.pytorch.org/whl/cu124
sv-env/bin/pip install scipy librosa huggingface-hub munch einops descript-audio-codec pydub transformers soundfile pyyaml \
                       hydra-core jiwer tensorboard accelerate tqdm "setuptools<81" piper-tts faster-whisper "av<16"
git clone --depth 1 https://github.com/Plachtaa/seed-vc.git

# 3. fine-tune the 22.05 kHz xlsr-tiny preset (base weights and helper models download on the first start)
cd seed-vc
../sv-env/bin/python train.py --config configs/presets/config_dit_mel_seed_uvit_xlsr_tiny.yml --dataset-dir ../data/en \
        --run-name speaker --batch-size 4 --max-steps 8000 --save-every 500 --num-workers 2

# 4. synthesize with it (needs the nvidia lib path of sv-env for faster-whisper, as above)
sv-env/bin/python tools/voice_synth.py lang/voice-lines.json work --language de --reference REF.wav \
        --mode vc --vc-backend seedvc --seedvc-dir seed-vc --seedvc-checkpoint seed-vc/runs/speaker/ft_model.pth \
        --seedvc-config seed-vc/runs/speaker/config_dit_mel_seed_uvit_xlsr_tiny.yml \
        --piper-model de_DE-thorsten-high.onnx --pronunciations lang/voice-pronunciations.json --takes 8
```

- **Training length matters.** About 1 s per step: 2000 steps (35 min) already converts, but kept less of the voice; 8000 steps (about 2.2 h) was judged
  "much better" by ear. The loss stays near 0.3-0.35 throughout and says nothing about quality. Training resumes from the newest
  `DiT_epoch_*_step_*.pth` in `runs/NAME/` when the command is started again with a higher `--max-steps`; `ft_model.pth` is the last state.
- Conversion needs no seed and the whole stage is faster than Chatterbox VC (a 9 s line in about 35 s with 4 takes). `--seedvc-steps` (default 30) and
  `--seedvc-cfg-rate` (default 0.7) trade quality for speed. `tools/voice_seedvc.py` (callable on its own) imports Seed-VC's `inference.py`, loads the
  models once and runs it per file; it needs a checkout, none of Seed-VC's code is copied into this repository.
- The manifest stamp includes the checkpoint name, so switching checkpoints redoes every line.
- **Pass `--pronunciations` explicitly when the tools live outside the repository checkout:** the default path is `lang/voice-pronunciations.json` relative to
  the script's parent directory. If the file is not found nothing is applied and no error is shown (the manifest then also ignores edits to it).
- **Prepared word clips** for words the synthesizer cannot get right (German *orange* the colour is read like the fruit, with a spoken final e; no phoneme spelling
  fixed it, and the whole-line speed setting also stretches the final "sch"). Make the word once, keep it as a short WAV, and `voice_synth.py` cuts it into every line that contains it:
  `lang/voice-pronunciations.json` `{"de": {"orange": {"clip": "voice-clips/orange.wav"}}}`, clip at `lang/de/voice-clips/orange.wav` (path relative to `lang/LANG/`, any sample rate, mono,
  the word alone in the speaker's voice; an optional `"respell"` is the text Piper gets instead of the word). After the best take is chosen it is transcribed with word timestamps; every occurrence of
  the word is found, the cut points are moved to the quietest spot before the word and the first quiet spot after it (timestamps are off by up to ~50 ms), the clip is level-matched to the line's voiced speech
  and cross-faded in (15 ms). `tools/voice_clips.py --selftest` checks the splicing on synthetic audio. The manifest stamp contains the clip's hash, so changing the clip redoes the lines that use it;
  the output prints `clip 'orange': replaced 5.76-6.26 s by 0.98 s` per word, a word Whisper cannot find is reported and left as synthesized. Check the joins by ear.
  How the German clip was made: Piper source `[[ ˈoːˌʁɑ̃ːʒ ]]` at `length_scale` 2.5 (a slow, long word), converted by the Seed-VC fine-tune, then the over-long final "sch" cut off with a short fade
  (about 0.98 s); plain time-stretching and per-piece rendering both sounded worse. Clips are WAVs and therefore ignored by git like the other generated voice audio: keep a backup of `voice-clips/`.
- **Spectrum check:** `tools/voice_eqmatch.py ORIGINALS SYNTH OUT` compares the long-term spectrum of the originals and of the generated lines and filters the latter
  with the smoothed difference (numpy only; `--curve` writes the gain curve). With James the generated lines were already within about 3 dB, so it does not
  restore a "tinny" character; use it only if the printed band differences are large.

- You may skip this step for any line and put your own recording (a human voice actor, another TTS) at `work/LANG/<file>`: the next step only cares about the file.

## 3. Packing: `tools/voice_pack.py`

```sh
python3 -I tools/voice_pack.py lang/voice-lines.json work lang --language de --originals /tmp/voice-ref/en
```

For every row that has a file in `work/LANG/` it writes `lang/LANG/voice/<path below voice/>` as 22.05 kHz, 16-bit PCM, with the original's channel
count, leading/trailing silence trimmed (the lesson waits for the end of the file) and loudness matched to the English line (`--originals`; else -20 LUFS).
Needs `ffmpeg` and `ffprobe`.

Nothing is registered anywhere: the file name is the link.

## 4. How the game uses them

With language `LANG` active (Options -> Language; the same switch as the typing words), a voice line is looked up as

`lang/LANG/voice/<path>`  ←  the bank's `sound/voice/<path>` (the WAVs are read from the game folder) (e.g. `org/tod_l1r_1_001.wav`)

and played instead of the English recording when the file exists (`TypingVoiceOverride` in `src/game/typing_language.cpp`, used by
`src/port/audio/audio_output.h`). The length of the translated file (not the English one) controls how long the lesson waits for the line
(`VoiceFrames` in `src/game/world_tutorial.cpp`). A missing file silently falls back to English.

**Page timing with longer recordings.** The lesson scripts time their pages with fixed waits (op 0x42) that match the *English* voice. When a translated recording is
longer than the English one, the next page's voice would cut the first. `World::Impl::NoteVoiceStart` (world_tutorial.cpp) therefore compares the translated file
with the English recording of the bank when a voice line starts and stretches the timed waits (8 frames or more) that run under it by that ratio
(`TimedWaitFrames`, called by op 0x42 in `event_runner.cpp`); a shorter or equal recording changes nothing, and so does a missing file. Nothing has to be configured:
the lengths come from the WAV files themselves (`seconds` in the catalogue is only a hint for the translator). `TOD_TUT_TRACE=1` prints every voice start
with its ratio and every stretched wait; `TOD_TUT_WAITSCALE=1.5` forces a ratio for all voice lines to see it work. A quick list of the lines that came out
longer than the English: compare each packed file's duration with `seconds` (about 30 of the 256 German lines are more than 2 % longer, the worst at +17 to +40 %). The English bank is never modified.

**Where the lengths come from (pitfall: a voice that "does not wait").** The typing bank (format 6) embeds no WAV payloads, so it cannot tell how long a line is.
`VoiceFrames` / `NoteVoiceStart` therefore measure the file in the game folder (`GameWavFrames`: case-insensitive, because the install has `TOD_H_001.WAV` while the
bank says `tod_h_001.wav`) and, for a translated line, your file under `lang/LANG/voice/` (`TypingVoiceOverrideFrames`). If a length comes out as 0, op 0x74 ("wait
until the voice stream is idle") and the entry start return at once and the tutorial runs on while the voice still speaks, which looks like automatic skipping
(this happened in English from the bank change of 2026-12-03 until it was fixed). Check with `TOD_TUT_TRACE=1`: every `voice <id> (<path>): N frames` line must show
a plausible N (211 for `tod_h_001`) and `voice <id> at frame F: N frames (English M)` must have M > 0; `0 frames` means the path was not found (wrong case, missing
game file, a path outside `sound/`). A new language needs nothing else, but its WAVs must be real RIFF files (PCM or compressed, with a `fmt ` and a `data` chunk),
otherwise the length reads 0 and the line is not waited for.

Distribution: `lang/LANG/voice/` is just files next to `LANG.lang`; ship it with the language. The WAVs are generated from the game's
voice: keep them to your own use unless you have the right to distribute a clone of that voice.

## Quick check

```sh
python3 -I -c "import json;r=json.load(open('lang/voice-lines.json'));d=[x for x in r if x['language']=='de'];print(sum(x['translation']!='TODO' for x in d),'of',len(d),'translated')"
```

Start the tutorial in the target language and listen: lesson menu (`tod_l1r_m_*`, `tod_h_*`), lesson 1 (`tod_l1r_1_*` ...), key practice (`tod_w_*`),
result screen (`tod_res*`). `TOD_TUT_TRACE=1` prints the length in frames the lesson uses for each voice id.
