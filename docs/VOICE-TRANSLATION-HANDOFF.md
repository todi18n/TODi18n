# Handoff: German tutorial voice (delete this file when the work is done)

## Update 2026-12-01: all 256 lines done with the Seed-VC fine-tune; `todi18n` starts in German

- **Result:** timbre fixed by fine-tuning Seed-VC (xlsr-tiny, 22.05 kHz) on the 256 English recordings of James: 8000 steps (2000 steps converted but lost voice; the user judged 8000 "much better").
  Recipe and settings in `docs/VOICE-TRANSLATION.md` ("Route `--vc-backend seedvc`"); code `tools/voice_seedvc.py`, `voice_synth.py --vc-backend seedvc`.
  The whole set (256 translated lines, `--takes 8`, Piper `thorsten` + `lang/voice-pronunciations.json`) took about 2 h on refbox; packed with `voice_pack.py --originals` into
  `lang/de/voice/org/` (256 files, 49 MB, untracked because `*.wav` is ignored; decide about distribution, voice-clone caveat in the doc).
- **Where things are on refbox:** `~/voice-test/sv-env` (venv), `~/voice-test/seed-vc/runs/james/ft_model.pth` (+ `ft_model_2000.pth`, `DiT_epoch_*` every 500 steps), training data `~/voice-test/james-data`,
  catalogue copy `~/voice-test/tools/voice-lines.json`, raw takes `~/voice-test/work-sv8k/de` (copy on the dev machine: `/tmp/work-sv8k`, may be gone). The older Chatterbox takes: `~/voice-test/work/de`.
  To redo a line: edit the translation, copy the catalogue and pronunciations to refbox, run the synth command of the doc; only changed lines are redone (manifest).
- **`todi18n` alias** (`tools/pi/local/session/manual_port.sh`) now writes `language=de` into its session's profile ini before starting, so the tutorial plays the German voice.
  `TODI18N_LANG=en-US todi18n` starts in English; the Options screen still changes it during a run.
- **User's translation pass 2026-11-30/12-01:** spelling and grammar fixes applied, `§` (Paragrafenzeichen) for the Shift+3 key name (entry 215), "Eingabetaste" has an IPA pronunciation.
- **Not verified:** the new voice in the running game (lesson timing with the longer lines, result screen, menu lines), stereo originals. Tinny timbre judged on two test lines only; a spectrum match
  (`tools/voice_eqmatch.py`) showed the originals and the output within about 3 dB, so an EQ is not the fix.
- **Next:** menu text translation, see `docs/TUTORIAL-MENU-I18N-PLAN.md`.

The sections below are the history up to the first run; the quality findings about Chatterbox clone / VC are superseded by the Seed-VC route.

Goal: play the tutorial instructor's lines in German, in James's voice, from translations the user writes by hand. The pipeline and the
game hook exist and work (see `docs/VOICE-TRANSLATION.md` for how everything fits together). **Voice quality: route chosen (Piper thorsten -> Chatterbox VC, `--mode vc`), pending the user's ear on the results and a full run.**

## State (2026-11-29)

| Part | Status |
| --- | --- |
| `lang/voice-lines.json` | 256 lines, English transcribed, **all `translation` still `"TODO"`** (the user writes them) |
| `tools/voice_catalog.py` | done, tested (needs `~/.whisper-env`, the dictation venv, with its CUDA lib path; see the doc) |
| `tools/voice_synth.py` | works (Chatterbox Multilingual, zero-shot clone), but see quality below |
| `tools/voice_pack.py` | done, tested (22.05 kHz s16, trim, loudness) |
| Game hook (`TypingVoiceOverride`, `VoiceFrames`, `audio_output.h`) | built and unit-tested standalone; **never heard in the running game** |
| refbox (`ssh refbox`, RTX 3060 12 GB, Python 3.13, no sudo) | `~/voice-env` has chatterbox-tts + `setuptools<81`; scratch dir `~/voice-test` (`ref.wav` = `tod_l1r_m_000.wav`, `test-lines.json`, `ab.py`, `ab/`, `work/`) |

## Quality findings

Reference clip: `tod_l1r_m_000.wav` ("Hi, my name is James ...", from `voice_catalog.py --export-wavs`). Test lines: `tod_l1r_1_001` (long) and `tod_l1r_m_002`
("Gut. Der Weg zum Blindschreiben.").

- Plain cloning (`voice_synth.py` defaults): timbre good, **very heavy American accent** in German.
- A/B on the same two lines (files in the user's `~/voice-listen/ab/`, scripts `ab.py`):
  - A = clone with `cfg_weight=0`: still accented.
  - B = German in Chatterbox's default voice, then `ChatterboxVC` to James's timbre: **user judged B better than A, but both "not-so-good"**.
- Whisper (back-transcription) says the long line is word-perfect, so intelligibility is fine; it fails on very short lines ("Weg" -> "Wex"/"Weck"). Whisper cannot judge accent, only ears can.
- B cost a little clarity ("Zehnfingerschreiben" became "10 Fingerschreib meine" once).
- Synthesis speed on the 3060: ~4 s per short line, ~30 s per long one; first line of a run adds model load time. German runs ~50 % longer than English.

## Update 2026-11-30: first run with the user's translations, heard in the game

- User translated 90 of 256 lines; all 90 were synthesized (`--mode vc --takes 8`, about 70 min on refbox, work dir `~/voice-test/work/de`, catalogue copy `~/voice-test/tools/voice-lines.json`),
  packed into `lang/de/voice/org/` (untracked, 90 files, 22 MB; a stale test file `tod_l1r_m_002.wav` was removed, it is still TODO) and **played in the game**.
- User's verdict: German is "pretty good already, but **not really like James**". Accent is fine, **timbre is the open problem** -> step 3 below (train a VC model
  on James, RVC or Seed-VC, on refbox) or try other settings first (reference clip choice: more than one clip, longer; `ChatterboxVC` has no strength knob).
- Not yet checked: lesson waits with the longer German lines (user did not report problems), result screen, menu lines, stereo originals.
- Run the game with the tutorial directly (the menus start plain HOTD2 otherwise, "Challenge mode"): scratch dir with `game`, `scenes`, `lang` symlinks and copies of the profile files, then
  `HOTD2_TUT_TRACE=1 ~/build/hotd2-linux/src/port/tod SCRATCH/game --audio --typing --tutorial 1 --typing-reference ~/tod-work/bank-ext/tut.bank`
  (the installed game's own `typing_reference.bank` lacks the tutorial stage; the window needs a click for keyboard focus).
- Piper's randomness: a line fixed by editing its translation is redone alone (manifest), e.g. `--only tod_h_006`. Run a second synth into a separate work dir while a long run is going.
- Uncommitted: `lang/voice-lines.json` (the user's translations) and `lang/de/` (generated audio; decide before committing, see the distribution caveat).

## Update 2026-11-29 (later)

- User judged Piper `thorsten` as source good (better than Chatterbox default, B). Only fault: it sometimes says "Taschtatur" (random per take) and the VC stage garbles words in ~half the takes.
- `voice_synth.py` now has `--mode vc --piper-model`, `--takes N` (Whisper back-transcription picks the best) and `lang/voice-pronunciations.json`. See docs/VOICE-TRANSLATION.md section 2. Tested on refbox (`~/voice-test`, piper voices in `piper/`, `faster-whisper`, `jiwer`, `av<16` installed in `~/voice-env`).
- Best 10-take result for the long test line: `~/voice-listen/ab5/tod_l1r_1_001.wav` (user has not listened yet). Steps 1 and 2 below are done; 3 only if the user is unhappy with timbre.

## Next steps (in this order)

1. **Better German source for the two-stage route (B).** Replace "default voice" by a native German speaker: Piper `thorsten` / `eva_k`, or Chatterbox with a
   German reference clip (Common Voice, any clean 10 s German speech), then `ChatterboxVC.generate(src, target_voice_path=james_ref)`. Judge by ear against B.
2. **Add the chosen route to `voice_synth.py`**: `--mode clone|vc`, `--source-voice FILE` (German reference for stage 1), and `--takes N` (several seeds, back-transcribe
   with faster-whisper `language=de`, keep the take closest to `translation`, e.g. lowest word error rate). Update `docs/VOICE-TRANSLATION.md` section 2 and the manifest stamp
   (mode, source voice, takes) accordingly.
3. **If timbre/accent is still not good enough: train a voice-conversion model on James** (RVC or Seed-VC, on refbox). Training data: the English
   recordings of the instructor (`voice/org/tod_*`, ~256 lines, plus `tod_*` of other groups; export with `voice_catalog.py --export-wavs`). Then convert the German
   source of step 1 with it. This is the real "fine-tune"; budget a few hours on the 3060. Document the training recipe in `docs/VOICE-TRANSLATION.md`.
4. **Hear it in the game.** Put a few packed files into `lang/de/voice/org/` (see `voice_pack.py`), start the tutorial in German
   (`tod` target, language de; run notes in `docs/tod-parity/tutorial/README.md` and the memory note about scratch dirs), check lesson timing with longer lines
   (`HOTD2_TUT_TRACE=1`) and that the translated length drives the waits. Not yet verified: result screen and menu lines, stereo originals (packer keeps channel count).
5. Short lines (letters `tod_w_001..026`, "Weg", ...): re-roll with `--only NAME --seed N --force`, respell for pronunciation, or record by hand.
6. User translates the 256 lines (`translation` in `lang/voice-lines.json`); decide whether generated WAVs are shipped (voice-clone distribution caveat in the doc) or only
   the tools + catalogue.

## Gotchas

- Chatterbox needs `setuptools<81` (Perth watermarker imports `pkg_resources`), otherwise `TypeError: 'NoneType' object is not callable`.
- Whisper env: run `~/.whisper-env/bin/python -I` with `LD_LIBRARY_PATH` set to the venv's `nvidia/{cublas,cudnn,cuda_nvrtc}/lib` (see `~/bin/dictate`).
- Whisper mishears spoken letters/symbols ("Hey!" = A, "Colin" = colon); `tod_w_001..026` English was set to A-Z by hand. `voice_catalog.py` never overwrites hand-edited rows.
- Language code = folder name: `lang/de/voice/...` sits next to `lang/de.lang`; `TypingVoiceOverride` uses the active typing language.
- Nothing translated has been committed, and no generated audio is in the repo.
