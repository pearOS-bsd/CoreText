#!/usr/bin/env python3
"""mksubst.py APPLE.tsv CANDIDATES.tsv OUTDIR [NAME...]: build the substitute fonts for the Apple names in CANDIDATES (apple PostScript name <TAB> free font file).
For each name the free font is copied under Apple's names (PostScript name, family, style, full name, typographic names) and
  - hhea / OS2 typo / OS2 win ascent, descent and line gap are set to the numbers CoreText answers on the Mac (apple tsv, per 2048 em),
  - if the advance of the sample text differs from Apple's by more than 1 % every horizontal measure (outlines, advances, kerning, anchors) is scaled by Apple's / ours,
  - hinting programs are dropped (they would be wrong after scaling), copyright/licence name records are kept, a record says what was changed.
Only glyf fonts. The licence of each source font decides whether the result may ship: the name table keeps the licence strings; a font with a reserved font name must not keep that name (we rename everything)."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fontTools.ttLib import TTFont
from fontmetrics import metrics

def scale_x(obj, k, seen):
    """scale the horizontal numbers of GPOS values and anchors in place"""
    if id(obj) in seen: return
    seen.add(id(obj))
    if isinstance(obj, (list, tuple)):
        for o in obj: scale_x(o, k, seen)
    elif isinstance(obj, dict):
        for o in obj.values(): scale_x(o, k, seen)
    elif hasattr(obj, '__dict__'):
        for a, v in list(vars(obj).items()):
            if a in ('XAdvance', 'XPlacement', 'XCoordinate') and isinstance(v, int): setattr(obj, a, round(v * k))
            elif not isinstance(v, (int, float, str, bytes, type(None))): scale_x(v, k, seen)

def build(src, idx, a, out):
    f = TTFont(src, fontNumber=idx)
    if 'glyf' not in f: raise SystemExit('%s: not a glyf font' % src)
    upem = f['head'].unitsPerEm; m = metrics(src, idx)
    k = a['w'] / m['w'] if m['w'] else 1.0
    if abs(k - 1) <= 0.01: k = 1.0
    if k != 1.0:
        glyf, hmtx = f['glyf'], f['hmtx']
        for gn in f.getGlyphOrder():
            g = glyf[gn]
            if g.isComposite():
                for c in g.components: c.x = round(c.x * k)
            elif g.numberOfContours > 0:
                c = g.coordinates
                for i in range(len(c)): c[i] = (round(c[i][0] * k), c[i][1])
            if g.numberOfContours != 0: g.recalcBounds(glyf)
            adv, lsb = hmtx[gn]
            hmtx[gn] = (round(adv * k), round(lsb * k))
        if 'GPOS' in f: scale_x(f['GPOS'].table, k, set())
        if 'kern' in f:
            for t in f['kern'].kernTables: t.kernTable = {p: round(v * k) for p, v in t.kernTable.items()}
    for t in ('fpgm', 'prep', 'cvt ', 'hdmx', 'LTSH', 'VDMX', 'gasp'):
        if t in f: del f[t]
    for gn in f.getGlyphOrder():
        g = f['glyf'][gn]
        if hasattr(g, 'program') and g.numberOfContours != 0:
            from fontTools.ttLib.tables import ttProgram
            p = ttProgram.Program(); p.fromBytecode(b''); g.program = p
    e = lambda v: int(round(v * upem / 2048.0))
    asc, desc, lead = e(a['asc']), e(a['desc']), e(a['lead'])
    h = f['hhea']; h.ascent, h.descent, h.lineGap = asc, -desc, lead
    o = f['OS/2']; o.sTypoAscender, o.sTypoDescender, o.sTypoLineGap = asc, -desc, lead
    o.usWinAscent, o.usWinDescent = asc, desc
    if o.version >= 4: o.fsSelection |= 1 << 7                      # USE_TYPO_METRICS: the same numbers everywhere
    ps, fam, style, full = a['ps'], a['family'], a['style'], a['full']
    nm = f['name']
    keep = [n for n in nm.names if n.nameID in (0, 7, 8, 9, 10, 11, 12, 13, 14, 15)]
    nm.names = keep
    for pid, eid, lid in ((3, 1, 0x409), (1, 0, 0)):
        for nid, val in ((1, fam), (2, style), (3, ps + ';pearOS'), (4, full), (6, ps), (16, fam), (17, style)):
            nm.setName(val, nid, pid, eid, lid)
    nm.setName('Substitute for %s built by pearOS tools/mksubst.py from %s: names, vertical metrics%s changed' % (ps, os.path.basename(src), ', horizontal scale %.4f' % k if k != 1.0 else ''), 10, 3, 1, 0x409)
    f['post'].formatType = 3.0 if hasattr(f['post'], 'formatType') else f['post'].formatType   # no glyph names: smaller
    f['post'].extraNames = []; f['post'].mapping = {}
    f.save(out)
    return k

if __name__ == '__main__':
    if len(sys.argv) < 4: sys.exit(__doc__)
    apple = {}
    for ln in open(sys.argv[1], encoding='utf-8'):
        c = ln.rstrip('\n').split('\t')
        if len(c) < 6: continue
        kv = {x.split('=')[0]: float(x.split('=')[1]) for x in c[5:] if '=' in x}
        kv.update(ps=c[1], family=c[2], style=c[3], full=c[4])
        apple.setdefault(c[1], kv)
        if c[0] != c[1]: apple.setdefault(c[0], kv)
    os.makedirs(sys.argv[3], exist_ok=True)
    want = set(sys.argv[4:])
    for ln in open(sys.argv[2]):
        if ln.startswith('#') or not ln.strip(): continue
        c = ln.rstrip('\n').split('\t')
        if want and c[0] not in want: continue
        a = apple.get(c[0])
        if not a or not os.path.exists(c[1]): print('skip', c[0]); continue
        out = os.path.join(sys.argv[3], a['ps'].lstrip('.') .replace('/', '_') + '.ttf')
        k = build(c[1], int(c[2]) if len(c) > 2 else 0, a, out)
        print('%s <- %s  (x scale %.4f)  %s' % (a['ps'], os.path.basename(c[1]), k, out))
