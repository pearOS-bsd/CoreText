# CoreText

CoreText: fonts, glyphs, layout.

**Status (2026-12-29): first implementation, not used by the image yet.**  299 of the 486 CoreText symbols that the programs
and frameworks of macOS 26.7.2 import (`tools/imports-rank.tsv`): 374 of the 427 imports of the programs and 1574 of the 1827
imports of the frameworks.  It is one piece of a cache of our own for pearOS (see `docs/development/CACHE-LIBRARIES.md` in
https://github.com/pearOS-bsd/docs).

Our own code (BSD-2-Clause) over HarfBuzz (`upstream/harfbuzz`, MIT: shaping, metrics, glyph outlines), ICU (`libicucore`:
bidi, line breaking) and the public CoreGraphics API (outlines are filled as paths).

| file | what |
|---|---|
| `src/CTFontFile.c` | font files, faces, named instances, the list of installed fonts |
| `src/CTFontDescriptor.c` | CTFontDescriptor, CTFontCollection, CTFontManager (registration lasts as long as the process) |
| `src/CTFont.c` | CTFont: metrics, names, traits, tables, glyphs, outlines, drawing, UI fonts, fallback |
| `src/CTLine.c` | CTLine, CTRun, CTRunDelegate: itemising, shaping, carets, truncation, justification |
| `src/CTFrame.c` | CTTypesetter, CTFramesetter, CTFrame |
| `src/CTParagraphStyle.c` | CTParagraphStyle, CTTextTab |

## Test against Apple's

`sh tools/diff-run.sh <fonts repository>/upstream` on a Mac (workflow `coretext-diff`): the same program, built against
Apple's library and against ours, reads the same font files and prints metrics, glyphs, positions, lines and frames; a
number may differ by 0.002.  macOS 26.7.2, x86_64:

| section | equal lines | what differs |
|---|---|---|
| font (OFL fonts, static and variable) | 363 / 380 | glyph boxes of the variable font by a few thousandths of a point |
| line | 1173 / 1425 | justification that stretches a space past half an em (also with a ligature) |
| rtl (Hebrew, Arabic, Devanagari) | 297 / 456 | status bit 16 of runs, carets inside kerned clusters, **no kashida justification** |
| frame | 134 / 134 | |
| system (the Mac's fonts by name, 28 UI fonts) | 344 / 364 | symbolic trait class of fonts without one in OS/2, Courier's cap and x height |

The two test programs also run on pearOS (live system with the Mac cache disk) with the same counts.

`tools/floors.txt` holds the percentages CI requires.

## Not done

Vertical text, ruby, `CTGlyphInfo`, font downloading and validation, the font manager's daemon side (`fontd`: registration is
per process), text styles by content size category (constants only), private functions the system imports
(`CTFontGetLanguageAwareOutsets`, `...ExuberatedLineHeight...` and others), emoji and other colour glyphs are not drawn (only
outlines), font smoothing (text is filled as paths: pixels are not Apple's), the fallback cascade is a short list by script, not
Apple's preference lists.

## Upstream sources (starting point)
`upstream/` holds unmodified source of other open projects (see [PROVENANCE.md](PROVENANCE.md): origin, commit, licence), taken so that this repository starts from working code instead of from nothing.  Our own work goes beside it, not inside it.
The survey of the projects these come from: https://github.com/pearOS-bsd/docs/blob/main/development/EXISTING-PROJECTS.md

