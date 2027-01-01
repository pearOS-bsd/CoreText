# CoreText

CoreText: fonts, glyphs, layout.

**Status (2026-12-29): first implementation, not used by the image yet.**  368 of the 486 CoreText symbols that the programs
and frameworks of macOS 26.7.2 import (`tools/imports-rank.tsv`): 406 of the 427 imports of the programs and 1699 of the 1827
imports of the frameworks.  It is one piece of a cache of our own for pearOS (see `docs/development/CACHE-LIBRARIES.md` in
https://github.com/pearOS-bsd/docs).

Our own code (BSD-2-Clause) over HarfBuzz (`upstream/harfbuzz`, MIT: shaping, metrics, glyph outlines), ICU (`libicucore`:
bidi, line breaking) and the public CoreGraphics API (CoreGraphics rasterises the glyphs; colour glyphs through
HarfBuzz's paint interface).

| file | what |
|---|---|
| `src/CTFontFile.c` | font files, faces, named instances, the list of installed fonts |
| `src/CTFontDescriptor.c` | CTFontDescriptor, CTFontCollection, CTFontManager (registration lasts as long as the process) |
| `src/CTFont.c` | CTFont: metrics, names, traits, tables, glyphs, outlines, drawing, UI fonts, fallback |
| `src/CTLine.c` | CTLine, CTRun, CTRunDelegate: itemising, shaping, carets, truncation, justification |
| `src/CTFrame.c` | CTTypesetter, CTFramesetter, CTFrame |
| `src/CTParagraphStyle.c` | CTParagraphStyle, CTTextTab |
| `src/CTColor.c` | colour glyphs |
| `src/CTExtra.c` | line heights, text styles, outsets, variation axes, collections, manager and small queries (`src/CTStyleData.h`: values measured on macOS) |

## Differential gate

CI fails when a section drops below `tools/floors.txt`, or when a line differs from Apple's in a way that
`tools/known-<arch>.txt` does not list.  The run writes the current list to `build/diff/known-<arch>.txt` (in the CI
artifact): after an intended change, copy it over `tools/`.

## Test against Apple's

`sh tools/diff-run.sh <fonts repository>/upstream` on a Mac (workflow `coretext-diff`): the same program, built against
Apple's library and against ours, reads the same font files and prints metrics, glyphs, positions, lines and frames; a
number may differ by 0.002.  macOS 26.7.2, x86_64:

| section | equal lines | what differs |
|---|---|---|
| font (OFL fonts, static and variable) | 364 / 380 | glyph boxes of the variable font by half a font unit |
| line | 1411 / 1423 | carets of a kerned pair with ligatures or kerning set by attribute, six single lines of truncation and carets |
| rtl (Hebrew, Arabic, Devanagari) | 400 / 456 | **no kashida justification**, token placement and width in some mixed-direction cuts, Devanagari clusters |
| frame | 134 / 134 | |
| system (the Mac's fonts by name, 28 UI fonts) | 361 / 364 | widths of two of Apple's variable fonts, one status bit |
| extra (line heights, text styles, outsets, axes, carets, emoji) | 143 / 144 | one vertical translation |
| asking, objects, justify, glyphinfo | all | |

The pearOS live system gave the same counts as macOS in earlier rounds; this round was run on macOS only.

`tools/floors.txt` holds the percentages CI requires.

## Not done

Vertical text, ruby, glyph info by name or character collection, kashida justification, font downloading and validation, the font manager's daemon side
(`fontd`: registration is per process), 118 of the imported symbols (mostly the private glyph storage, typesetter and line
decoration calls of AppKit), Apple's fallback preference lists.  Over our own CoreGraphics, which draws no glyphs yet,
text would be filled outlines.

## Upstream sources (starting point)
`upstream/` holds unmodified source of other open projects (see [PROVENANCE.md](PROVENANCE.md): origin, commit, licence), taken so that this repository starts from working code instead of from nothing.  Our own work goes beside it, not inside it.
The survey of the projects these come from: https://github.com/pearOS-bsd/docs/blob/main/development/EXISTING-PROJECTS.md

