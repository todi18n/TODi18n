# Translating todi18n

You do not need to build anything or read any code: the translation tool is inside the game.

## 1. Translate in Configuration Mode

1. Start todi18n and choose **Configuration mode** on the main menu drum.
2. Pick your language on the film strip (a flag per language). Each language shows how much of it is translated ("N % translated").
3. Choose **Edit**. The editor lists every word list of the game. Entries that still show the English text carry the yellow tag `EN`;
   change them to your language and they count as translated. **Reset** returns an entry to the shipped text.
4. Rules the editor enforces: an entry has at most 80 characters, and a word may not repeat inside a growing list (pools, `KEYS`, `SHORT`).
   The game types your words on the keyboard layout of your language, so type them as a player would.
5. Choose **Export**. The game writes `todi18n-CODE.json` (CODE = the language code, e.g. `todi18n-fr.json`) to the folder you pick.
   It lists only what you changed. **Import** reads such a file back, so you can check it or continue on another computer.

Your edits are also saved by the game and used at once in Drill, Arcade, Boss mode and the quizzes.

A new language needs more than words (letters, keyboard, glyphs); open an issue first.

## 2. Send it in

Translations are collected in **https://github.com/todi18n/TODi18n-translations**, not in this repository.

- With git: fork it, add your file as `submissions/CODE/todi18n-CODE.json`, open a pull request and tick the licence box.
- Without git: open an issue there and attach the file (zip it if GitHub refuses the extension).

A maintainer checks the file, bakes it into the language pack (`build/bake_translations lang CODE todi18n-CODE.json`, see
[DICTIONARY-KEYS.md](DICTIONARY-KEYS.md#shipping-a-translation)) and credits you in [TRANSLATORS.md](../TRANSLATORS.md). Native-speaker
review of existing languages is just as welcome as new words: the languages that most need it are named in [TOD-LANGUAGES.md](TOD-LANGUAGES.md).

## Licence

Your translation is licensed under the [MIT license](../LICENSE) like the rest of the project. The pull request template asks you to confirm that.
Credit is by GitHub handle and only if you want it.
