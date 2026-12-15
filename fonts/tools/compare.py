#!/usr/bin/env python3
"""compare.py APPLE-ALL.tsv CANDIDATES.tsv: for each line of CANDIDATES (apple PostScript name <TAB> path of a free font [<TAB> collection index])
print Apple's numbers (from fontprobe all) next to the free font's and the ratios; the substitute has to match advance width (w) first, then ascent + descent."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fontmetrics import metrics
apple = {}
for ln in open(sys.argv[1], encoding='utf-8'):
    c = ln.rstrip('\n').split('\t')
    kv = {x.split('=')[0]: float(x.split('=')[1]) for x in c[5:] if '=' in x}
    apple[c[1]] = kv
print('%-26s %-22s %8s %8s %8s %8s' % ('apple', 'free font', 'width', 'ascent', 'descent', 'glyphs'))
for ln in open(sys.argv[2]):
    if ln.startswith('#') or not ln.strip(): continue
    c = ln.rstrip('\n').split('\t'); a = apple.get(c[0])
    if not a: print('%-26s (not in the Apple list)' % c[0]); continue
    if not os.path.exists(c[1]): print('%-26s (%s not installed here)' % (c[0], c[1])); continue
    m = metrics(c[1], int(c[2]) if len(c) > 2 else 0)
    r = lambda x, y: ('%7.1f%%' % (100.0 * x / y)) if y else '      -'
    print('%-26s %-22s %8s %8s %8s %5d/%d' % (c[0], m['ps'][:22], r(m['w'], a['w']), r(m['asc'], a['asc']), r(m['desc'], a['desc']), m['glyphs'], a['glyphs']))
