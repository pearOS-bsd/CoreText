#!/usr/bin/env python3
"""checksubst.py APPLE.tsv DIR: every .ttf of DIR (built by mksubst.py) must answer to Apple's PostScript name, family and style, and its
ascent, descent, leading and sample advance (fontmetrics.py, 2048 em) must be within 0.5 % of what CoreText answers on the Mac."""
import sys, os, glob
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fontmetrics import metrics
apple = {}
for ln in open(sys.argv[1], encoding='utf-8'):
    c = ln.rstrip('\n').split('\t')
    if len(c) < 6: continue
    apple.setdefault(c[1], dict(family=c[2], **{x.split('=')[0]: float(x.split('=')[1]) for x in c[5:] if '=' in x}))
bad = n = 0
for p in sorted(glob.glob(os.path.join(sys.argv[2], '*.ttf'))):
    m = metrics(p); a = apple.get(m['ps'])
    n += 1
    if not a: print('%s: PostScript name %s is not Apple\'s' % (p, m['ps'])); bad += 1; continue
    errs = []
    if m['family'] != a['family']: errs.append('family %r != %r' % (m['family'], a['family']))
    for k in ('asc', 'desc', 'w'):
        if abs(m[k] - a[k]) > 0.005 * a[k]: errs.append('%s %.1f != %.1f' % (k, m[k], a[k]))
    if abs(m['lead'] - a['lead']) > 1: errs.append('lead %.1f != %.1f' % (m['lead'], a['lead']))
    print('%-22s %s' % (m['ps'], 'ok' if not errs else 'DIFFERS: ' + '; '.join(errs)))
    bad += bool(errs)
print('%d substitutes, %d differ' % (n, bad))
sys.exit(1 if bad or not n else 0)
