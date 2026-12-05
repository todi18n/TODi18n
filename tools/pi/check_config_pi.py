#!/usr/bin/env python3
"""Configuration Mode check on a Raspberry Pi test machine (session s43). Runs on the laptop, drives `play` on the Pi over ssh.

Nothing is compiled on the Pi: cross-build `play` (see docs/tod-parity/config-mode/SPIKES.md, "Raspberry Pi"), copy it with
`lang/`, `game`, `scenes` and a `tut.bank` into a private directory <dir> on the Pi (default ~/h2s43, never the shared ~/h2bench:
another session may run the game there), put `username=XX` into its hotd2re_settings.ini (the `play` target blocks on a username
prompt otherwise) and run, with the laptop's `dictionary_markers` (tests/dictionary_markers_tool.cpp, built natively):

    python3 -I tools/pi/check_config_pi.py --markers ~/s43-work/dictionary_markers --lang en,hi,ko,ar --out ~/s43-work/pi-check

Per language: A. `play --config` (ini language=CODE): Enter (editor opens), shot of the editor; Escape; Left+Enter = Import of the
marker file (HOTD2_DIALOG_AUTO=<dir>/dialog) -> the user override file must appear.  B. `--drill 1`, `--arcade 1`, `--boss 1`:
the prompts that appear are collected; for the Drill every prompt must be a marker word's cell string. Frame rate (ctl `frame`
delta) and peak RSS (VmHWM) are recorded for the editor and the Drill. --video offscreen (default) renders with the Pi's GLES2
into an off-screen EGL surface, which is what to use while someone else holds the HDMI output (KMSDRM allows only one DRM master).
"""
import argparse, json, os, subprocess, sys, time

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--host', default='pi3')
    ap.add_argument('--dir', default='h2s43')
    ap.add_argument('--markers', required=True, help='native dictionary_markers binary')
    ap.add_argument('--lang-dir', default=os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../lang'))
    ap.add_argument('--lang', default='en,hi,ko,ar')
    ap.add_argument('--out', required=True)
    ap.add_argument('--video', default='offscreen')
    ap.add_argument('--boot-wait', type=float, default=25, help='seconds the strip needs before Enter is accepted (Pi 3: long; Enters during the load are swallowed)')
    ap.add_argument('--editor-wait', type=float, default=40)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    ctlpy = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'ctl.py'))
    R = '/home/user/%s' % a.dir if a.dir[0] != '/' else a.dir

    def ssh(cmd, timeout=180):
        return subprocess.run(['ssh', a.host, cmd], capture_output=True, text=True, timeout=timeout).stdout

    def ctl(*args):
        return ssh('cd %s && python3 ctl.py --sock %s/s43.ctl %s' % (R, R, ' '.join(args)))

    def state():
        try:
            return json.loads(ctl('state'))
        except Exception:
            return {}

    def stop():
        ssh("kill $(pgrep -u $USER -x play) 2>/dev/null; sleep 3; rm -f %s/s43.ctl" % R)

    def start(*args, env=''):
        stop()
        ssh('cd %s && (SDL_VIDEO_DRIVER=%s HOTD2_CTL=%s/s43.ctl HOTD2_LOBBY=127.0.0.1:9 %s setsid nohup ./play game --audio --renderer gles2 '
            '--width 640 --height 480 --typing --tod-front --typing-reference tut.bank %s > play.log 2>&1 < /dev/null &)' %
            (R, a.video, R, env, ' '.join(args)))
        for _ in range(120):
            if state().get('mode') is not None: return
            time.sleep(1)

    def rss():
        o = ssh("grep VmHWM /proc/$(pgrep -u $USER -x play)/status").split()
        return int(o[1]) // 1024 if len(o) > 1 else -1

    def fps(seconds=6):
        f0, t0 = state().get('frame', 0), time.time()
        time.sleep(seconds)
        f1 = state().get('frame', 0)
        return round((f1 - f0) / (time.time() - t0), 1)

    def shot(name):
        ssh('cd %s && rm -f x.png && python3 ctl.py --sock %s/s43.ctl shot %s/x.png' % (R, R, R))
        subprocess.run(['scp', '-q', '%s:%s/x.png' % (a.host, R), os.path.join(a.out, name)])

    def prompts_until(seconds):
        seen, t0 = set(), time.time()
        while time.time() - t0 < seconds:
            for p in state().get('prompts', []): seen.add(p['text'])
            if seen and time.time() - t0 > 5: break
            time.sleep(0.5)
        return seen

    base_ini = ssh('cat %s/hotd2re_save.bin.typing.ini' % R)
    results = {}
    try:
        for code in a.lang.split(','):
            fcode = 'en-GB' if code == 'en' else code
            tmp = os.path.join(a.out, code); os.makedirs(tmp, exist_ok=True)
            subprocess.run([a.markers, 'markers', a.lang_dir, code, os.path.join(tmp, 'markers.json'), os.path.join(tmp, 'cells.txt')], check=True,
                           capture_output=True)
            cells = set(open(os.path.join(tmp, 'cells.txt'), encoding='utf-8').read().split('\n')) - {''}
            ini = ''.join(l + '\n' for l in base_ini.splitlines() if not l.startswith('language='))
            if code != 'en': ini += 'language=%s\n' % code
            r = {'notes': []}
            uf = '%s/hotd2re_save.bin.typing.lang-%s.json' % (R, fcode)
            ssh("cat > %s/hotd2re_save.bin.typing.ini <<'EOF'\n%sEOF\nrm -f %s; mkdir -p %s/dialog; rm -f %s/dialog/todi18n-%s.json" % (R, ini, uf, R, R, fcode))
            subprocess.run(['scp', '-q', os.path.join(tmp, 'markers.json'), '%s:%s/dialog/todi18n-%s.json' % (a.host, R, fcode)])
            # A. editor + import
            start('--config', env='HOTD2_DIALOG_AUTO=%s/dialog' % R)
            time.sleep(a.boot_wait)
            ctl('press', 'enter'); time.sleep(2)      # language chosen -> action strip (Import, Export, Edit)
            ctl('press', 'enter'); time.sleep(a.editor_wait)   # Edit -> editor
            r['editor_rss_mb'] = rss(); r['editor_fps'] = fps()
            shot(code + '-editor.png')
            ctl('type', '"$(printf \'\\033\')"'); time.sleep(4)
            ctl('press', 'left'); time.sleep(1.5); ctl('press', 'left'); time.sleep(1.5); ctl('press', 'enter'); time.sleep(6)   # Edit -> Export -> Import
            r['imported'] = ssh('test -s %s && echo yes || echo no' % uf).strip() == 'yes'
            shot(code + '-import.png')
            stop()
            # B. Drill / Arcade / Boss
            for mode, args in (('drill', ('--drill', '1')), ('arcade', ('--arcade', '1')), ('boss', ('--boss', '1'))):
                start(*args)
                time.sleep(4)
                if mode == 'drill': ctl('press', 'enter')
                seen = prompts_until(90 if mode == 'drill' else 60)
                time.sleep(1.5)
                shot('%s-%s.png' % (code, mode))
                r[mode + '_fps'] = fps(4); r[mode + '_rss_mb'] = rss()
                r[mode + '_prompts'] = sorted(seen)
                r[mode + '_marker_prompts'] = sorted(seen & cells)
                if mode == 'drill':
                    r['drill_ok'] = bool(seen) and seen <= cells
                else:
                    r[mode + '_edited_words_seen'] = bool(seen & cells)
                stop()
            ssh('rm -f %s' % uf)
            results[code] = r
            print(code, json.dumps({k: v for k, v in r.items() if not k.endswith('prompts')}, ensure_ascii=False), flush=True)
    finally:
        stop()
        ssh("cat > %s/hotd2re_save.bin.typing.ini <<'EOF'\n%sEOF" % (R, base_ini))
        json.dump(results, open(os.path.join(a.out, 'results.json'), 'w'), indent=1, ensure_ascii=False)

if __name__ == '__main__':
    main()
