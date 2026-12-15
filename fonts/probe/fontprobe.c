/* fontprobe: what Apple's CoreText says about the fonts of the Mac (the evidence our substitute fonts are measured against).
 *   fontprobe all            one line per PostScript name CoreText knows: family, style, units per em, ascent, descent, leading, cap height, x height, glyphs, width of a test string
 *   fontprobe names N...     what CTFontCreateWithName gives for each requested name (the name an application asks for -> what it gets)
 *   fontprobe ui             the fonts of CTFontCreateUIFontForLanguage for every UI font type
 * Metrics are taken at 2048 points (font units for a 2048 unit em; the unitsPerEm column tells the rest).
 * Build on a Mac: clang -O1 -Wall fontprobe.c -framework CoreText -framework CoreFoundation -o fontprobe */
#include <CoreText/CoreText.h>
#include <stdio.h>
#include <string.h>

static void cs(CFStringRef s, char *b, size_t n) { if (!s || !CFStringGetCString(s, b, n, kCFStringEncodingUTF8)) b[0] = 0; }

static void line(const char *asked, CTFontRef f)
{
	char ps[256], fam[256], sty[256], full[256];
	CFStringRef a = CTFontCopyPostScriptName(f), b = CTFontCopyFamilyName(f), c = CTFontCopyName(f, kCTFontStyleNameKey), d = CTFontCopyFullName(f);
	cs(a, ps, sizeof ps); cs(b, fam, sizeof fam); cs(c, sty, sizeof sty); cs(d, full, sizeof full);
	CTFontRef big = CTFontCreateCopyWithAttributes(f, 2048, NULL, NULL);
	UniChar t[] = { 'H','a','m','b','u','r','g','e','f','o','n','s','t','i','v' }; CGGlyph g[15];
	CTFontGetGlyphsForCharacters(big, t, g, 15);
	double w = CTFontGetAdvancesForGlyphs(big, kCTFontOrientationHorizontal, g, NULL, 15);
	printf("%s\t%s\t%s\t%s\t%s\tupem=%u\tasc=%.1f\tdesc=%.1f\tlead=%.1f\tcap=%.1f\tx=%.1f\tglyphs=%ld\tw=%.1f\n", asked ? asked : "", ps, fam, sty, full,
	       CTFontGetUnitsPerEm(big), CTFontGetAscent(big), CTFontGetDescent(big), CTFontGetLeading(big), CTFontGetCapHeight(big), CTFontGetXHeight(big),
	       (long)CTFontGetGlyphCount(big), w);
	CFRelease(big);
	if (a) CFRelease(a); if (b) CFRelease(b); if (c) CFRelease(c); if (d) CFRelease(d);
}

int main(int argc, char **argv)
{
	if (argc >= 2 && !strcmp(argv[1], "all")) {
		CFArrayRef l = CTFontManagerCopyAvailablePostScriptNames();
		for (CFIndex i = 0; l && i < CFArrayGetCount(l); i++) {
			CTFontRef f = CTFontCreateWithName(CFArrayGetValueAtIndex(l, i), 12, NULL);
			if (f) { line(NULL, f); CFRelease(f); }
		}
		return 0;
	}
	if (argc >= 3 && !strcmp(argv[1], "names")) {
		for (int i = 2; i < argc; i++) {
			CFStringRef n = CFStringCreateWithCString(NULL, argv[i], kCFStringEncodingUTF8);
			CTFontRef f = CTFontCreateWithName(n, 12, NULL);
			if (f) { line(argv[i], f); CFRelease(f); } else printf("%s\t-\n", argv[i]);
		}
		return 0;
	}
	if (argc >= 2 && !strcmp(argv[1], "ui")) {
		for (int t = 0; t < 30; t++) {
			CTFontRef f = CTFontCreateUIFontForLanguage((CTFontUIFontType)t, 0, NULL);
			char b[32]; snprintf(b, sizeof b, "ui-%d", t);
			if (f) { line(b, f); CFRelease(f); }
		}
		return 0;
	}
	fprintf(stderr, "usage: fontprobe all | names NAME... | ui\n");
	return 2;
}
