# CoreText

CoreText: fonts, glyphs, layout.

**Status: step 1 (inventory) done; step 2 started (2026-12-16): `CTParagraphStyle` and `CTTextTab` (data objects, no fonts needed) written as real CF objects, 9 functions of the SDK's CoreText headers; defaults are guesses until `ct-diff.yml` (same program against Apple's and ours) has run.  Everything that needs fonts (CTFont, CTLine, CTFrame ...) is still not implemented.  It is one piece of a cache of our own for pearOS (see `docs/development/CACHE-LIBRARIES.md` in https://github.com/pearOS-bsd/docs).

Source: our own.

## Upstream sources (starting point)
`upstream/` holds unmodified source of other open projects (see [PROVENANCE.md](PROVENANCE.md): origin, commit, licence), taken so that this repository starts from working code instead of from nothing.  Our own work goes beside it, not inside it.
The survey of the projects these come from: https://github.com/pearOS-bsd/docs/blob/main/development/EXISTING-PROJECTS.md

## Parity inventory (step 1, 2026-12-15)
`tools/inventory.py` (run on a macOS runner by `.github/workflows/ct-inventory.yml`) lists every public function of the SDK's CoreText headers that Apple's library exports and how often the pearOS sources call it (`tools/usage.txt`, 31 distinct functions, 74 call sites in apps, AppKit, SDK tests).  The most used: `CTFontCreateUIFontForLanguage`, `CTLineGetTypographicBounds`, `CTLineCreateWithAttributedString`, `CTFontGetSize`, `CTFontCopyPostScriptName`, `CTFontCreateWithName`.

Why nothing is implemented yet: CoreText metrics and glyph positions depend on the font files (SF, Helvetica, Menlo of the Mac).  Apple's fonts may not go into a repository, and a free font has different metrics, so "the same program, the same pixels" cannot be tested for CoreText until the owner decides which fonts the image ships (open decision in `docs/development/NO-MAC-INVENTORY.md`, line "Fonts").  Once that is decided the same method as in `CoreGraphics` applies: one test program against Apple's CoreText (macOS runner) and against ours, outputs diffed.
