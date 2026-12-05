"""Boot the TOD build the way a player does and end on the Drill selection, with the language chosen in the Options menu:
story intro -> title -> main menu -> Options -> Language (cycled until it reads LANGUAGE_NAME) -> back -> Drill mode.
Start the game WITHOUT --typing / --drill (``tod game --renderer gles2 --width 640 --height 480 --typing-reference tut.bank``):
--typing means --direct (no boot), the shortcuts skip the front end. Used by drill_chain.py (env LANGUAGE_NAME=German)."""
import os, time
import drill_session as D

def mode(): 
    s = D.state(); return s['mode'] if s else None

def wait_mode(m, timeout=120):
    t0 = time.time()
    while time.time() - t0 < timeout:
        if mode() == m: return True
        time.sleep(0.5)
    return False

def highlighted_menu_entry(im):
    """The main menu's selected entry: the tallest text line among the entries under the title logo."""
    ls = [l for l in D.ocrlib.lines(im) if 330 <= l[1] <= 440 and 180 <= l[0] <= 460]
    return max(ls, key=lambda l: l[3])[4] if ls else ''

def goto_menu_entry(name, key='down', limit=20):
    for _ in range(limit):
        cur = highlighted_menu_entry(D.shot())
        D.log('main menu on', cur)
        if name in cur.replace(' ', ''): return True
        D.press(key); time.sleep(1.2)
    return False

def language_value(im):
    """The Options screen's Language row value (red text right of the label)."""
    row = im.crop((330, 280, 640, 330)).resize((930, 150))
    return ' '.join(l[4] for l in D.ocrlib.lines(row))

def select_language(name):
    D.press(*(['down'] * 8)); time.sleep(1)   # Difficulty, Life, Continue, Word Size, 2 sound tests, Blood, Display, -> Language
    for i in range(40):
        v = language_value(D.shot()); D.log('language reads', v)
        flat = v.replace(' ', '')
        if name.upper() in flat or flat.endswith(name.upper()[-4:]): return True   # red-on-blue text loses leading letters ('GERMAN' reads 'RMAN')
        D.press('right'); time.sleep(4)   # a switch loads the language's word lists
    return False

def boot_to_drill_menu(language='German'):
    D.log('boot: waiting for the story intro'); wait_mode(11, 60); time.sleep(3)
    D.press('enter'); D.log('boot: skipped the story intro, waiting for the title'); wait_mode(3, 60); time.sleep(1.5)
    D.press('enter'); D.log('boot: title -> main menu'); wait_mode(4, 60); time.sleep(3)
    if not goto_menu_entry('OPTIONS'): raise SystemExit('boot: Options not found in the main menu')
    D.press('enter'); time.sleep(4)
    if not select_language(language): raise SystemExit('boot: language %s not found' % language)
    D.log('boot: language is %s' % language)
    D.press(*(['down'] * 4)); time.sleep(1); D.press('enter'); time.sleep(4)   # Sound settings, 2 Player keyboard setup, Default, EXIT: leave Options at the bottom
    ini = os.path.join(os.environ.get('GAME_DIR', os.path.expanduser('~/tod-clean')), 'hotd2re_save.bin.typing.ini')
    D.log('boot: saved setting:', [l for l in open(ini).read().split() if l.startswith('language')] if os.path.exists(ini) else 'no ini yet')
    if not goto_menu_entry('DRILL', 'up'): raise SystemExit('boot: Drill mode not found in the main menu')
    D.press('enter'); time.sleep(4); D.log('boot: on the Drill selection')
