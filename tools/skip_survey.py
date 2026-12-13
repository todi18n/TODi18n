"""Classify the models a port run skipped (World::Impl::Draw: slot not loaded) from its stderr log.

Run the port with TOD_SKIPLOG=1 TOD_SKIPCOUNT=1 TOD_MODREQ=-1 (see docs/tod-parity/MODEL-ID-AUDIT.md, "Skip survey"), then:
    python3 -I tools/skip_survey.py play.log [more logs]

Each skipped model gets one class, judged at its last logged skip:
  tail    it was loaded, then the script released it (op 0x51) or its pol file (op 0x53): a draw after the script's unload, like the original
  never   never loaded before the skip (a release without a load counts: the script releases files the original loads on demand):
          a HOTD2 actor TOD replaces, an id Tod_e does not use, or a file the original opens by itself
  loaded  requested and not released, but still skipped (a load race, or a model that is not in its file)
Models skipped fewer than 64 times are load races at scene changes; only sustained ones are listed, grouped by drawing task and file.
"""
import collections
import json
import os
import re
import sys

MAPS = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'docs', 'tod-parity', 'phase3', 'assets-tables_maps.json')
NAMES = {v['tod']: k for k, v in json.load(open(MAPS))['pol']['files'].items() if v.get('tod')}


def classify(path):
    files, models, out, count = {}, {}, {}, {}
    everf, everm = set(), set()  # files / models that were loaded at some point so far
    for line in open(path, errors='replace'):
        m = re.match(r'POLREQ op (5[23]) file (\d+) ', line)
        if m:
            files[int(m[2])] = m[1]
            if m[1] == '52':
                everf.add(int(m[2]))
            continue
        m = re.match(r'ONDEMAND pol file (\d+) ', line)
        if m:
            files[int(m[1])] = 'OD'
            everf.add(int(m[1]))
            continue
        m = re.match(r'MODREQ op (5[01]) model (\d+) ', line)
        if m:
            models[int(m[2])] = m[1]
            if m[1] == '50':
                everm.add(int(m[2]))
            continue
        m = re.match(r'SKIP model (\d+) \(0x\w+\) frame (\d+) fn (\w+) pol (\d+) tod (-?\d+)', line)
        if m:
            out[int(m[1])] = dict(fn=m[3], pol=int(m[4]), first=int(m[2]))
            continue
        m = re.match(r'SKIPN model (\d+) .* n (\d+) first', line)
        if m and int(m[1]) in out:
            k = int(m[1])
            count[k] = int(m[2])
            out[k]['lastm'], out[k]['lastf'] = models.get(k), files.get(out[k]['pol'])
    for k, o in out.items():
        o['n'] = count.get(k, 1)
        o.setdefault('lastm', models.get(k))
        o.setdefault('lastf', files.get(o['pol']))
        released = (o['lastm'] == '51' and k in everm) or (o['lastf'] == '53' and o['pol'] in everf)
        o['cls'] = 'tail' if released else 'never' if o['lastm'] is None and o['lastf'] is None or o['lastf'] == '53' or o['lastm'] == '51' else 'loaded'
    return out


def main():
    for path in sys.argv[1:]:
        out = classify(path)
        total = collections.Counter((v['cls'], 'sustained' if v['n'] >= 64 else 'brief') for v in out.values())
        print(f'{path}: {len(out)} distinct skipped models {dict(total)}')
        groups = collections.defaultdict(list)
        for k, v in out.items():
            if v['cls'] != 'tail' and v['n'] >= 64:
                groups[(v['cls'], v['pol'], NAMES.get(v['pol'], '?'), v['fn'])].append((k, v['n'], v['first']))
        for (cls, pol, name, fn), rows in sorted(groups.items(), key=lambda x: -max(r[1] for r in x[1])):
            rows.sort()
            print(f'  {cls:6} {name} ({pol}) task {fn}: {len(rows)} models {rows[0][0]}..{rows[-1][0]}, max n {max(r[1] for r in rows)}, first frame {min(r[2] for r in rows)}')


if __name__ == '__main__':
    main()
