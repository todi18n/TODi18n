#!/usr/bin/env python3
"""Build / refresh the tutorial menu-text catalogue (lang/menu-strings.json).

The tutorial's menu texts are pre-rendered English sprites of the typing bank. This catalogue lists every such text sprite once, so a
translator can give it a translation that the game draws as live text instead (see docs/TUTORIAL-MENU-I18N-PLAN.md). Same convention as
lang/voice-lines.json: one JSON object per (sprite, language):

  id           sprite id (hex string, the Todus sprite id the tutorial draws)
  english      the text as it reads on the sprite
  language     ISO 639-1 code ("de")
  translation  the target-language text; "TODO" = keep the English sprite
  description  where the sprite is used
  pair         0, or the offset of the unselected sprite of the same text from this (selected / highlighted) id: +1 mostly, -1 for a few
  kind         heading | title (green title bar), entry | box (a bar: filled when selected, outlined otherwise), label | yellow | result | caption (plain text), boxrow (5 labels over 5 boxes),
               slide | slidec (a lecture paragraph, wrapped to `width`; left-aligned / centred lines; `\\n` breaks a line, `[F]` is a keycap)
  width        px of the sprite's box: the translation is shrunk to fit it

The English inventory below was read off contact sheets made with tools/tutorial_sprites.sh (2026-12-01). Entries marked "check" in
their description were hard to read where sprites overlapped on the sheet; confirm them in game before relying on them.

  python3 tools/menu_catalog.py lang/menu-strings.json [--language de]

Re-running keeps every existing `translation` (and a hand-edited `description` / `english`); rows are merged by (id, language), and a new
language gets TODO rows. The German rows below are the seed for `de`.
"""
import argparse, json, sys
from pathlib import Path

PLACEHOLDER = "TODO"

# (id, kind, english, pair, description, German)
INVENTORY = [
    # --- lesson set headings (drawn at 376, 72 over the green bar; kSetHeading) and the film strip's labels
    (0xC20, "heading", "Basic Tutorial", False, "Lesson 1 set menu heading", "Grundkurs"),
    (0xC77, "heading", "Master the Key Positions", False, "Lesson 2 set menu heading (also the Lesson 2 entry's practice title)", "Tastenpositionen meistern"),
    (0xCAD, "heading", "THE ROAD TO FAST TYPING!", False, "Lesson 4 heading bar (separate from the lecture title CBC, same words; confirmed in game)", "DER WEG ZUM SCHNELLEN TIPPEN!"),
    (0xCEB, "heading", "FREE WORDS TRAINING", False, "Lesson 5 (options screen) heading", "TRAINING MIT FREIEN WÖRTERN"),
    (0xDDD, "heading", "CUSTOMIZED KEY TRAINING", False, "Lesson 3 (key registration) heading", "TRAINING MIT EIGENEN TASTEN"),
    (0xC26, "label", "Lesson_1", False, "Corner label of the lesson set menus and practice screens", "Lektion_1"),
    (0xC83, "label", "Lesson_2", False, "Corner label, lesson 2", "Lektion_2"),
    (0xCB0, "label", "Lesson_3", False, "Corner label, lesson 3", "Lektion_3"),
    (0xCC6, "label", "Lesson_4", False, "Corner label, lesson 4", "Lektion_4"),
    (0xCEC, "label", "Lesson_5", False, "Corner label, lesson 5", "Lektion_5"),
    (0xD0C, "yellow", "Lesson_1", False, "Film strip of the lesson select (yellow)", "Lektion_1"),
    (0xD0D, "yellow", "Lesson_2", False, "Film strip of the lesson select (yellow)", "Lektion_2"),
    (0xD0E, "yellow", "Lesson_3", False, "Film strip of the lesson select (yellow)", "Lektion_3"),
    (0xD0F, "yellow", "Lesson_4", False, "Film strip of the lesson select (yellow)", "Lektion_4"),
    (0xEC5, "yellow", "Lesson_5", False, "Film strip of the lesson select (yellow)", "Lektion_5"),
    (0xD9B, "caption", "TUTORIAL MODE", False, "Title of the lesson select (white serif capitals, drawn as Configuration Mode's film strip titles)", "TUTORIAL-MODUS"),
    (0xCEE, "caption", "This is where you will learn how to type! With a lot of practice, you'll soon master touch-typing!", False, "Lesson select: speech box for the first three seconds", "Hier lernst du, wie man tippt! Mit viel Übung beherrschst du bald das Zehnfingersystem!"),
    (0xCEF, "caption", "This is a tutorial for you to master the basic finger movements!", False, "Lesson select: speech box of lesson 1", "Hier meisterst du die grundlegenden Fingerbewegungen!"),
    (0xCF0, "caption", "This is a tutorial for you to master the key positions!", False, "Lesson select: speech box of lesson 2", "Hier meisterst du die Tastenpositionen!"),
    (0xCF3, "caption", "This is a course where you can select only the keys that you want to learn and practice them!", False, "Lesson select: speech box of lesson 3", "In diesem Kurs wählst du nur die Tasten aus, die du lernen und üben möchtest!"),
    (0xCF1, "caption", "You're now going to be taught how to touch-type quickly!", False, "Lesson select: speech box of lesson 4", "Jetzt lernst du, wie man schnell im Zehnfingersystem tippt!"),
    (0xCF2, "caption", "Practice only the things that you like by selecting word length and whether or not to use special keys.", False, "Lesson select: speech box of lesson 5", "Übe nur das, was dir gefällt: Wähle die Wortlänge und ob Sonderzeichen vorkommen."),
    (0xCF4, "caption", "You can't select this yet!", False, "Lesson select: speech box of a locked lesson", "Das kannst du noch nicht auswählen!"),
    # --- lesson 1 entries (kList0) and Return
    (0xC27, "entry", "The Road to Touch-Typing", True, "Lesson 1 set menu entry", "Der Pfad zum Zehnfingersystem"),
    (0xC29, "entry", "Left Hand Finger Training", True, "Lesson 1 set menu entry", "Training für die Finger der linken Hand"),
    (0xC2B, "entry", "Right Hand Finger Training", True, "Lesson 1 set menu entry", "Training für die Finger der rechten Hand"),
    (0xC2D, "entry", "Shift Special Keys", True, "Lesson 1 set menu entry", "Sonderzeichen mit der Umschalttaste"),
    (0xC2F, "entry", "Return", True, "Lesson 1 set menu entry: back to the lesson select", "Zurück"),
    # --- title bars of the lesson 1 practice screens (green bar, dark text)
    (0xC21, "title", "The Road to Touch-Typing", False, "Title bar of the first lecture / practice", "Der Pfad zum Zehnfingersystem"),
    (0xC23, "title", "Left Hand Finger Training", False, "Title bar", "Training für die Finger der linken Hand"),
    (0xC24, "title", "Right Hand Finger Training", False, "Title bar", "Training für die Finger der rechten Hand"),
    (0xC25, "title", "Shift Special Keys", False, "Title bar", "Sonderzeichen mit der Umschalttaste"),
    # --- lesson 2 entries (kList1) and Return
    (0xC84, "entry", "The important keys", True, "Lesson 2 set menu entry", "Die wichtigsten Tasten"),
    (0xC86, "entry", "Master the normal keys", True, "Lesson 2 set menu entry", "Normale Tasten meistern"),
    (0xC88, "entry", "Master the special keys", True, "Lesson 2 set menu entry", "Sonderzeichen meistern"),
    (0xC8A, "entry", "General Key Test", True, "Lesson 2 set menu entry", "Allgemeine Tastenprüfung"),
    (0xC8C, "entry", "Return", True, "Lesson 2 set menu entry: back to the lesson select (also lesson 5's list base)", "Zurück"),
    # --- title bars of the lesson 2 practice screens
    (0xC74, "title", "The important keys (Adv.)", False, "Title bar", "Die wichtigsten Tasten (fortgeschritten)"),
    (0xC75, "title", "The important keys (Basic)", False, "Title bar", "Die wichtigsten Tasten (einfach)"),
    (0xC76, "title", "The important keys-Final Test", False, "Title bar", "Die wichtigsten Tasten - Abschlussprüfung"),
    (0xC78, "title", "The normal keys (Basic)", False, "Title bar", "Normale Tasten (einfach)"),
    (0xC79, "title", "The normal keys (Adv.)", False, "Title bar", "Normale Tasten (fortgeschritten)"),
    (0xC7A, "title", "The normal keys-Final Test", False, "Title bar", "Normale Tasten - Abschlussprüfung"),
    (0xC7B, "title", "The special keys (Basic)", False, "Title bar", "Sonderzeichen (einfach)"),
    (0xC7C, "title", "The special keys (Adv.)", False, "Title bar (confirmed in game)", "Sonderzeichen (fortgeschritten)"),
    (0xC7D, "title", "The special keys-Final Test", False, "Title bar", "Sonderzeichen - Abschlussprüfung"),
    (0xC7E, "title", "General Key Test", False, "Title bar", "Allgemeine Tastenprüfung"),
    # --- lesson 3 questions (3 rows with selected / plain) and the lecture lines
    (0xCB1, "entry", "No. Tell me again please", True, "Lesson 4 question row 1", "Nein. Bitte erkläre es noch einmal"),
    (0xCB3, "entry", "No. I want to type my own way", True, "Lesson 4 question row 2", "Nein. Ich möchte auf meine Art tippen"),
    (0xCB5, "entry", "Yes. I'll try to type better!", True, "Lesson 4 question row 3", "Ja. Ich versuche, besser zu tippen!"),
    (0xCBC, "caption", "THE ROAD TO FAST TYPING!", False, "Lesson 4 lecture title", "DER WEG ZUM SCHNELLEN TIPPEN!"),
    (0xCBD, "caption", "1. Keep the Home Position", False, "Lecture line", "1. Die Grundstellung halten"),
    (0xCBE, "caption", "2. Only move your fingers", False, "Lecture line", "2. Nur die Finger bewegen"),
    (0xCBF, "caption", "3. Practice, practice, practice!", False, "Lecture line", "3. Üben, üben, üben!"),
    (0xCC0, "caption", "Did you understand everything?", False, "Question above the lesson 3 rows", "Hast du alles verstanden?"),
    (0xCC1, "title", "CUSTOM TRAINING", False, "Title bar (lesson 4 practice)", "EIGENES TRAINING"),
    # --- lesson 4 (key registration) and lesson 5 (free words) menus
    (0xDCD, "caption", "KEY REGISTRATION", False, "Lesson 3 registration panel", "TASTENAUSWAHL"),
    (0xDCE, "caption", "LETTER FREQUENCY", False, "Lesson 3 letter count panel", "ANZAHL DER BUCHSTABEN"),
    (0xDDC, "box", "START TRAINING", True, "Lesson 3 menu", "TRAINING STARTEN"),
    (0xCC7, "box", "Start Training", True, "Lesson 5 options", "Training starten"),
    (0xCC9, "box", "Word length", True, "Lesson 5 options row label", "Wortlänge"),
    (0xCCB, "box", "Numbers", True, "Lesson 5 options row label", "Zahlen"),
    (0xCCD, "box", "Shift special keys", True, "Lesson 5 options row label", "Umschalt-Zeichen"),
    (0xCCF, "box", "No. of zombies", True, "Lesson 5 options row label", "Anzahl der Zombies"),
    (0xDCA, "box", "3 LETTERS", True, "Lesson 3 letter count row (selected id; the plain one is id - 1)", "3 BUCHSTABEN"),
    (0xDCC, "box", "5 LETTERS", True, "Lesson 3 letter count row", "5 BUCHSTABEN"),
    (0xDC4, "box", "10 LETTERS", True, "Lesson 3 letter count row (selected id; the plain one is id - 1; confirmed in game)", "10 BUCHSTABEN"),
    (0xDC6, "box", "20 LETTERS", True, "Lesson 3 letter count row", "20 BUCHSTABEN"),
    (0xDC8, "box", "30 LETTERS", True, "Lesson 3 letter count row", "30 BUCHSTABEN"),
    (0xCD1, "box", "EXIT", True, "Lesson 3 / 5 menus", "ZURÜCK"),
    (0xCD3, "box", "Shortest", True, "Lesson 5 word length value", "Kürzeste"),
    (0xCD5, "box", "Short", True, "Lesson 5 word length value", "Kurz"),
    (0xCD7, "box", "Medium", True, "Lesson 5 word length value", "Mittel"),
    (0xCD9, "box", "Long", True, "Lesson 5 word length value", "Lang"),
    (0xCDB, "box", "Longest", True, "Lesson 5 word length value", "Längste"),
    (0xCDD, "box", "ON", True, "Lesson 5 numbers / shift keys value", "AN"),
    (0xCDF, "box", "OFF", True, "Lesson 5 numbers / shift keys value", "AUS"),
    # --- practice screens: result, retry, ready
    (0xC55, "box", "NO", True, "Retry question", "NEIN"),
    (0xC72, "box", "YES", True, "Retry question", "JA"),
    (0xC57, "result", "RETRY?", False, "Retry question", "NOCH EINMAL?"),
    (0xC5A, "result", "TRAINING IS OVER!", False, "End of a lesson", "TRAINING BEENDET!"),
    (0xCA5, "result", "READY?", False, "Before a test", "BEREIT?"),
    (0xCA6, "result", "RESULT", False, "Result screen", "ERGEBNIS"),
    (0xCA7, "result", "TYPING SPEED ANALYSIS", False, "Result screen", "ANALYSE DER TIPPGESCHWINDIGKEIT"),
    (0xCA8, "result", "EXTRA TRAINING", False, "Result screen", "ZUSATZTRAINING"),
    (0xCAB, "result", "YOU NEED TO TRY AGAIN", False, "Result screen", "DU MUSST ES NOCH EINMAL VERSUCHEN"),
    (0xC81, "result", "YOUR WORST 5 KEYS", False, "Result screen of the General Key Test (confirmed in game)", "DEINE 5 SCHLECHTESTEN TASTEN"),
    # --- lecture slides (phase 2): drawn centred at x 376 by the lesson scripts' lesson_objects; `[F]` = a keycap, `\n` = a line break
    # --- key help of the left panel: not sprites (ids 0x1001..), the labels left of the keycaps; 60 px wide, wrapped to two lines when longer
    #     (breaks at spaces, after "-" and at a soft hyphen U+00AD, which shows a "-" only where the line breaks)
    (0x1001, "label", "SELECT:", False, "Key help label (Up/Down), lesson menus", "Auswahl:"),
    (0x1002, "label", "OK:", False, "Key help label (Enter), lesson menus", "OK:"),
    (0x1003, "label", "SKIP:", False, "Key help label (Enter), lectures and results", "Überspringen:"),
    (0x1004, "label", "Delete a Letter:", False, "Key help label (Backspace), key registration", "Buchstabe löschen:"),
    (0x1005, "label", "Start the Lesson:", False, "Key help label (Enter), key registration", "Lektion starten:"),
    (0xC82, "boxrow", "1st 2nd 3rd 4th 5th", False, "Result screen of the General Key Test: the labels over the five boxes of the worst keys", "1. 2. 3. 4. 5."),
    (0xC31, "result", "Merits", False, "Lesson 1 lecture heading", "Vorteile"),
    (0xC32, "result", "Home Position keys", False, "Lesson 1 lecture heading (check: not seen in a trace)", "Tasten der Grundstellung"),
    (0xC33, "result", "Technique to maintain the Home Position", False, "Lesson 1 lecture heading (check: not seen in a trace)", "So behältst du die Grundstellung"),
    (0xC34, "slide", "1. Of course, learn to type correctly.\n2. Leave work early and go to karaoke\n3. You'll look as cool as James.", False, "Lesson 1 lecture, the merits list",
     "1. Natürlich: richtig tippen lernen.\n2. Früher Feierabend und ab zum Karaoke\n3. Du wirkst so cool wie James."),
    (0xC35, "slidec", "From your left little finger to your right little finger\n[A] [S] [D] [F] [J] [K] [L] [;]", False, "Lesson 1 lecture, the home row",
     "Vom kleinen Finger links bis zum kleinen Finger rechts\n[A] [S] [D] [F] [J] [K] [L] [;]"),
    (0xC37, "slide", "Your left and right index fingers should always\nbe touching the marks on the [F] and [J] keys.", False, "Lesson 1 lecture, the index fingers",
     "Beide Zeigefinger sollten immer die Markierungen auf den Tasten [F] und [J] berühren."),
    (0xC51, "result", "If you can't touch-type...", False, "Lesson 1 lecture, Shift keys page", "Wenn du nicht blind tippen kannst..."),
    (0xC52, "result", "Try pressing the Shift key", False, "Lesson 1 lecture, Shift keys page", "Drück mal die Umschalttaste"),
    (0xC53, "slide", "This is an important technique\nto maintain the Home Position.", False, "Lesson 1 lecture, Shift keys page", "Das ist eine wichtige Technik, um die Grundstellung zu halten."),
    (0xC54, "slide", "Display symbols when the\nShift Key is held down with\nanother key.", False, "Lesson 1 lecture, Shift keys page", "Mit gedrückter Umschalttaste und einer weiteren Taste erscheinen Sonderzeichen."),
    (0xC58, "result", "Touch-typing is...", False, "Lesson 1 lecture heading", "Das Zehnfingersystem ist..."),
    (0xC59, "result", "The Home Position is...", False, "Lesson 1 lecture heading", "Die Grundstellung ist..."),
    (0xC5C, "result", "ATTENTION", False, "Lecture heading (check: not seen in a trace)", "ACHTUNG"),
    (0xC5D, "result", "Left hand index finger", False, "Left Hand Finger Training: finger name", "Zeigefinger der linken Hand"),
    (0xC5E, "result", "Left hand middle finger", False, "Left Hand Finger Training: finger name", "Mittelfinger der linken Hand"),
    (0xC5F, "result", "Left hand ring finger", False, "Left Hand Finger Training: finger name", "Ringfinger der linken Hand"),
    (0xC60, "result", "Left hand little finger", False, "Left Hand Finger Training: finger name", "Kleiner Finger der linken Hand"),
    (0xC61, "result", "Right hand index finger", False, "Right Hand Finger Training: finger name", "Zeigefinger der rechten Hand"),
    (0xC62, "result", "Right hand middle finger", False, "Right Hand Finger Training: finger name", "Mittelfinger der rechten Hand"),
    (0xC63, "result", "Right hand ring finger", False, "Right Hand Finger Training: finger name", "Ringfinger der rechten Hand"),
    (0xC64, "result", "Right hand little finger", False, "Right Hand Finger Training: finger name", "Kleiner Finger der rechten Hand"),
    (0xC6C, "result", "Left Shift special keys", False, "Shift Special Keys: heading", "Sonderzeichen mit der linken Umschalttaste"),
    (0xC6D, "result", "Right Shift special keys", False, "Shift Special Keys: heading", "Sonderzeichen mit der rechten Umschalttaste"),
    (0xC6E, "result", "Shift special keys...", False, "Shift Special Keys: heading", "Sonderzeichen mit der Umschalttaste..."),
    (0xC6F, "result", "L & R Shift key distribution", False, "Shift Special Keys: heading", "Linke und rechte Umschalttaste"),
    (0xC70, "result", "Not looking at the keyboard", False, "Lesson 1 lecture, subtitle", "Nicht auf die Tastatur schauen"),
    (0xC71, "result", "A basic finger moving technique", False, "Lesson 1 lecture, subtitle", "Eine grundlegende Fingertechnik"),
    (0xC8E, "slide", "Remember [K] [S] [T] [N] [H]\n[M] [Y] [R] [W] and [D]", False, "Lesson 2 lecture (Japanese romaji letters)", "Merke dir [K] [S] [T] [N] [H]\n[M] [Y] [R] [W] und [D]"),
    (0xC8F, "slide", "Remember where the vowel\nkeys and the Home Position\nkeys [F] and [J] are!", False, "Lesson 2 lecture", "Merke dir, wo die Vokaltasten und die Grundstellungstasten [F] und [J] liegen!"),
    (0xC90, "slide", "Master all the letter positions.", False, "Lesson 2 lecture", "Lerne alle Buchstabenpositionen."),
    (0xC91, "slide", "Learn the positions of the\nletters as well as the numbers!", False, "Lesson 2 lecture", "Lerne die Positionen der Buchstaben und der Zahlen!"),
    (0xC92, "slide", "Learn the symbol key positions!", False, "Lesson 2 lecture", "Lerne die Positionen der Sonderzeichen!"),
    (0xC93, "slide", "Learn the necessary\nShift special keys!", False, "Lesson 2 lecture", "Lerne die nötigen Sonderzeichen mit der Umschalttaste!"),
    (0xC96, "slide", "This is a final test!\nDestroy 30 zombies without\ngetting a Rank D or lower.", False, "Final Test announcement", "Das ist die Abschlussprüfung! Zerstöre 30 Zombies, ohne Rang D oder schlechter zu bekommen."),
    (0xC97, "slide", "Finally, this test covers all the keys.\nDestroy 50 zombies without getting\nRank D or lower!", False, "General Key Test announcement", "Zum Schluss prüft dieser Test alle Tasten. Zerstöre 50 Zombies, ohne Rang D oder schlechter zu bekommen!"),
    (0xCAE, "result", "GOOD LUCK!", False, "Lesson 4: after the unlock cinematic", "VIEL GLÜCK!"),
    (0xCB7, "slide", "To keep the Home Position,\nyour index fingers should always\nbe touching the [F] and [J] keys.", False, "Lesson 4 lecture page 1", "Um die Grundstellung zu halten, sollten deine Zeigefinger immer die Tasten [F] und [J] berühren."),
    (0xCB9, "slide", "If you move your palms,\nyou'll make typing errors.\nOnly move your fingers!", False, "Lesson 4 lecture page 2", "Wenn du die Handflächen bewegst, machst du Tippfehler. Bewege nur die Finger!"),
    (0xCBA, "slide", "The only way to type fast is\nthrough practice,\nso play ToD every day!", False, "Lesson 4 lecture page 3", "Schnell tippen lernst du nur durch Üben - also spiel jeden Tag ToD!"),
]
# The plain (unselected) sprite of a pair is id + 1 unless listed here (offset from the selected id).
PAIR_OFFSET = {0xDDC: -1, 0xDCA: -1, 0xDCC: -1, 0xDC4: -1, 0xDC6: -1, 0xDC8: -1}
# Width in px of the sprite's box (what a translated text has to fit; boxes are drawn as bars, other kinds only need the text to fit).
WIDTH = {"entry": 209, "box": 128, "heading": 252, "title": 252, "label": 100, "yellow": 100, "result": 360, "caption": 360, "slide": 350, "slidec": 350, "boxrow": 320}
# Font size of a slide paragraph (default 20), written to the `pair` column of a slide row.
SIZE_ID = {0xC34: 18, 0xC35: 18, 0xC37: 18, 0xC53: 18, 0xC54: 18}
WIDTH_ID = {0xC55: 64, 0xC72: 64, 0xCD1: 64, 0xCC7: 256, 0xDDC: 256, 0xCB1: 256, 0xCB3: 256, 0xCB5: 256,
            0xDCA: 128, 0xDCC: 128, 0xDC4: 128, 0xDC6: 128, 0xDC8: 128}
# not inventoried: the rank letters 0xC99..0xCA4 (A, A-, A+ ... need no translation), the key-row pictures 0xC1C..0xC1D / 0xC39..0xC4F (keycaps),
# the Japanese-only text sprites (0xC1E, C1F, C22, C36, C38, C5B, C65..C6B, C94, C95, CB8) and the DC5000 spec sheet 0xCAF (right of the unlock cinematic).


def pack(rows, language, directory):
    """LANG.menu, read by src/game/tutorial_text.cpp: one line per translated row, `ID<TAB>kind<TAB>pair<TAB>width<TAB>text`, ID in hex."""
    lines = ["# tutorial menu texts (generated by tools/menu_catalog.py --pack from lang/menu-strings.json; edit the catalogue, not this file)"]
    for r in rows:
        if r["language"] != language or r["translation"] in (PLACEHOLDER, ""):
            continue
        text = r["translation"].replace("\t", " ").replace("\n", "\\n")
        lines.append(f'{int(r["id"], 16):X}\t{r["kind"]}\t{SIZE_ID.get(int(r["id"], 16), 0) if r["kind"] in ("slide", "slidec") else r.get("pair", 0)}\t{r.get("width", 0)}\t{text}')
    (directory / f"{language}.menu").write_text("\n".join(lines) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("catalogue")
    parser.add_argument("--language", default="de")
    parser.add_argument("--pack", metavar="DIR", help="also write DIR/LANG.menu: the translated rows in the shipping format")
    args = parser.parse_args()
    path = Path(args.catalogue)
    rows = json.loads(path.read_text(encoding="utf-8")) if path.exists() else []
    index = {(r["id"], r["language"]): r for r in rows}
    seed = args.language == "de"
    added = 0
    for sid, kind, english, pair, description, german in INVENTORY:
        key = (f"0x{sid:X}", args.language)
        row = index.get(key)
        if row is None:
            row = {"id": key[0], "english": english, "language": args.language,
                   "translation": german if seed else PLACEHOLDER, "description": description, "pair": PAIR_OFFSET.get(sid, 1) if pair else 0, "kind": kind, "width": WIDTH_ID.get(sid, WIDTH[kind])}
            rows.append(row)
            index[key] = row
            added += 1
        else:
            row.setdefault("pair", PAIR_OFFSET.get(sid, 1) if pair else 0)
            row.setdefault("kind", kind)
            row.setdefault("width", WIDTH_ID.get(sid, WIDTH[kind]))
    rows.sort(key=lambda r: (r["language"], int(r["id"], 16)))
    path.write_text(json.dumps(rows, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    todo = sum(1 for r in rows if r["language"] == args.language and r["translation"] == PLACEHOLDER)
    if args.pack:
        pack(rows, args.language, Path(args.pack))
    print(f"{path}: {len(rows)} rows, {added} added for {args.language}, {todo} still TODO")


if __name__ == "__main__":
    sys.exit(main())
