#!/usr/bin/env python3
"""fontmetrics.py FILE [INDEX]: the numbers fontprobe prints for a font, taken from the font file (fontTools), so a free substitute can be
compared with Apple's answers (apple-all.tsv) without a Mac.  Output: upem asc desc lead cap x glyphs w  at 2048 points like fontprobe.
CoreText's ascent / descent / leading are hhea ascender / -descender / lineGap (checked on Menlo: 1901 / 483 / 0 of 2048)."""
import sys
from fontTools.ttLib import TTFont

def metrics(path, index=0):
    f = TTFont(path, fontNumber=index)
    upem = f['head'].unitsPerEm; k = 2048.0 / upem
    h = f['hhea']; os2 = f['OS/2'] if 'OS/2' in f else None
    cmap = f.getBestCmap(); hm = f['hmtx']
    w = sum(hm[cmap[ord(c)]][0] for c in 'Hamburgefonstiv' if ord(c) in cmap) * k
    cap = getattr(os2, 'sCapHeight', 0) * k if os2 and os2.version >= 2 else 0
    xh = getattr(os2, 'sxHeight', 0) * k if os2 and os2.version >= 2 else 0
    ps = next((n.toUnicode() for n in f['name'].names if n.nameID == 6), '?')
    fam = next((n.toUnicode() for n in f['name'].names if n.nameID == 1), '?')
    return dict(ps=ps, family=fam, upem=upem, asc=h.ascent * k, desc=-h.descent * k, lead=h.lineGap * k, cap=cap, x=xh, glyphs=f['maxp'].numGlyphs, w=w)

if __name__ == '__main__':
    m = metrics(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 0)
    print('\t'.join([m['ps'], m['family'], 'upem=%d' % m['upem'], 'asc=%.1f' % m['asc'], 'desc=%.1f' % m['desc'], 'lead=%.1f' % m['lead'], 'cap=%.1f' % m['cap'], 'x=%.1f' % m['x'], 'glyphs=%d' % m['glyphs'], 'w=%.1f' % m['w']]))
