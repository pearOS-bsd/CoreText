/* Differential test of CoreText: the same program, built against Apple's library and against ours, reads the same
 * font files and prints what the API answers; the two outputs are compared (tools/cmp.py).
 * usage: ct_test section FONTDIR     sections: font line rtl frame system extra asking objects justify glyphinfo
 * FONTDIR: the upstream/ directory of the pearOS fonts repository.  BSD-2-Clause. */
#include <CoreText/CoreText.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <string.h>

static const char *dir;

#define N(x) (double)(x)
static void ps(const char *k, CFStringRef s)
{
    char b[512] = "(null)";
    if (s) CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8);
    printf("%s=%s\n", k, b);
}
static void pr(const char *k, CGRect r)
{
    if (CGRectIsNull(r)) printf("%s=null\n", k);
    else printf("%s=%.4f %.4f %.4f %.4f\n", k, N(r.origin.x), N(r.origin.y), N(r.size.width), N(r.size.height));
}
static CFStringRef S(const char *s) { return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8); }

static CTFontRef load(const char *file, CGFloat size)
{
    char p[1024];
    snprintf(p, sizeof p, "%s/%s", dir, file);
    CFURLRef u = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)p, strlen(p), false);
    CFArrayRef a = CTFontManagerCreateFontDescriptorsFromURL(u);
    CFRelease(u);
    if (!a || !CFArrayGetCount(a)) { printf("NOFONT %s\n", file); exit(1); }
    CTFontRef f = CTFontCreateWithFontDescriptor(CFArrayGetValueAtIndex(a, 0), size, NULL);
    CFRelease(a);
    return f;
}

static void path_cb(void *info, const CGPathElement *e)
{
    static const int n[] = { 1, 1, 2, 3, 0 };
    printf(" %d", (int)e->type);
    for (int i = 0; i < n[e->type]; i++) printf(" %.3f,%.3f", N(e->points[i].x), N(e->points[i].y));
}

static void font_report(const char *file, CGFloat size)
{
    CTFontRef f = load(file, size);
    printf("## font %s %.2f\n", file, N(size));
    CFStringRef s;
    ps("ps", s = CTFontCopyPostScriptName(f)); CFRelease(s);
    ps("family", s = CTFontCopyFamilyName(f)); CFRelease(s);
    ps("full", s = CTFontCopyFullName(f)); CFRelease(s);
    ps("style", s = CTFontCopyName(f, kCTFontStyleNameKey)); if (s) CFRelease(s);
    ps("version", s = CTFontCopyName(f, kCTFontVersionNameKey)); if (s) CFRelease(s);
    printf("size=%.4f upem=%u glyphs=%ld traits=%#x\n", N(CTFontGetSize(f)), CTFontGetUnitsPerEm(f), (long)CTFontGetGlyphCount(f), (unsigned)CTFontGetSymbolicTraits(f));
    printf("asc=%.5f desc=%.5f lead=%.5f cap=%.5f x=%.5f\n", N(CTFontGetAscent(f)), N(CTFontGetDescent(f)), N(CTFontGetLeading(f)), N(CTFontGetCapHeight(f)), N(CTFontGetXHeight(f)));
    printf("upos=%.5f uth=%.5f slant=%.5f\n", N(CTFontGetUnderlinePosition(f)), N(CTFontGetUnderlineThickness(f)), N(CTFontGetSlantAngle(f)));
    pr("bbox", CTFontGetBoundingBox(f));
    UniChar c[] = { 'H', 'a', 'm', 'b', 'u', 'r', 'g', 'f', 'i', 'A', 'V', ' ', '.', '0', 0xe9, 0x410, 0x3b1, 0xfffd, 0x4e00 };
    enum { K = sizeof c / sizeof c[0] };
    CGGlyph g[K];
    CGSize adv[K];
    CGRect box[K];
    printf("allglyphs=%d\n", CTFontGetGlyphsForCharacters(f, c, g, K));
    double sum = CTFontGetAdvancesForGlyphs(f, kCTFontOrientationHorizontal, g, adv, K);
    CGRect u = CTFontGetBoundingRectsForGlyphs(f, kCTFontOrientationHorizontal, g, box, K);
    for (int i = 0; i < K; i++) {
        printf("g U+%04X %u adv=%.5f box=%.3f %.3f %.3f %.3f\n", c[i], g[i], N(adv[i].width), N(box[i].origin.x), N(box[i].origin.y), N(box[i].size.width), N(box[i].size.height));
    }
    printf("sum=%.5f\n", sum);
    pr("union", u);
    for (int i = 0; i < 3; i++) {
        CGPathRef p = CTFontCreatePathForGlyph(f, g[i], NULL);
        printf("path %d:", i);
        if (p) { CGPathApply(p, NULL, path_cb); pr(" bb", CGPathGetPathBoundingBox(p)); CGPathRelease(p); } else printf(" none\n");
    }
    printf("name3="); s = CTFontCopyNameForGlyph(f, g[0]); ps("", s); if (s) CFRelease(s);
    CTFontRef half = CTFontCreateCopyWithAttributes(f, size / 2, NULL, NULL);
    printf("copy size=%.3f asc=%.5f\n", N(CTFontGetSize(half)), N(CTFontGetAscent(half)));
    CFRelease(half);
    CFDataRef t = CTFontCopyTable(f, kCTFontTableHead, 0);
    printf("head=%ld\n", t ? (long)CFDataGetLength(t) : -1L);
    if (t) CFRelease(t);
    CFRelease(f);
}

static CFAttributedStringRef astr(const char *text, CTFontRef font, CFDictionaryRef extra)
{
    CFMutableDictionaryRef d = extra ? CFDictionaryCreateMutableCopy(NULL, 0, extra)
                                     : CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (font) CFDictionarySetValue(d, kCTFontAttributeName, font);
    CFStringRef s = S(text);
    CFAttributedStringRef a = CFAttributedStringCreate(NULL, s, d);
    CFRelease(s);
    CFRelease(d);
    return a;
}

static void line_print(CTLineRef l)
{
    CGFloat a, d, ld;
    double w = CTLineGetTypographicBounds(l, &a, &d, &ld);
    CFRange r = CTLineGetStringRange(l);
    CFArrayRef runs = CTLineGetGlyphRuns(l);
    printf("line range=%ld,%ld glyphs=%ld runs=%ld w=%.4f a=%.4f d=%.4f l=%.4f ws=%.4f\n", (long)r.location, (long)r.length, (long)CTLineGetGlyphCount(l), (long)CFArrayGetCount(runs), w, N(a), N(d), N(ld), CTLineGetTrailingWhitespaceWidth(l));
    for (CFIndex i = 0; i < CFArrayGetCount(runs); i++) {
        CTRunRef run = CFArrayGetValueAtIndex(runs, i);
        CFIndex n = CTRunGetGlyphCount(run);
        CFRange rr = CTRunGetStringRange(run);
        CTFontRef f = CFDictionaryGetValue(CTRunGetAttributes(run), kCTFontAttributeName);
        CFStringRef name = f ? CTFontCopyPostScriptName(f) : NULL;
        char nb[256] = "?";
        if (name) { CFStringGetCString(name, nb, sizeof nb, kCFStringEncodingUTF8); CFRelease(name); }
        printf(" run %ld range=%ld,%ld status=%u font=%s w=%.4f\n", (long)i, (long)rr.location, (long)rr.length, (unsigned)CTRunGetStatus(run), nb, CTRunGetTypographicBounds(run, CFRangeMake(0, 0), NULL, NULL, NULL));
        CGGlyph g[256];
        CGPoint p[256];
        CGSize ad[256];
        CFIndex ix[256];
        if (n > 256) n = 256;
        CTRunGetGlyphs(run, CFRangeMake(0, n), g);
        CTRunGetPositions(run, CFRangeMake(0, n), p);
        CTRunGetAdvances(run, CFRangeMake(0, n), ad);
        CTRunGetStringIndices(run, CFRangeMake(0, n), ix);
        for (CFIndex k = 0; k < n; k++) printf("  %u@%ld %.4f,%.4f +%.4f\n", g[k], (long)ix[k], N(p[k].x), N(p[k].y), N(ad[k].width));
    }
}

static void line_report(const char *tag, const char *text, CTFontRef f, CFDictionaryRef extra)
{
    CFAttributedStringRef a = astr(text, f, extra);
    CTLineRef l = CTLineCreateWithAttributedString(a);
    printf("## line %s\n", tag);
    line_print(l);
    CFIndex len = CFAttributedStringGetLength(a);
    for (CFIndex i = 0; i <= len; i++) printf("off %ld %.4f\n", (long)i, N(CTLineGetOffsetForStringIndex(l, i, NULL)));
    double w = CTLineGetTypographicBounds(l, NULL, NULL, NULL);
    for (int k = -1; k <= 9; k++) printf("idx %d %ld\n", k, (long)CTLineGetStringIndexForPosition(l, CGPointMake(w * k / 8, 0)));
    printf("flush %.4f %.4f %.4f\n", CTLineGetPenOffsetForFlush(l, 0, 400), CTLineGetPenOffsetForFlush(l, 0.5, 400), CTLineGetPenOffsetForFlush(l, 1, 400));
    pr("image", CTLineGetImageBounds(l, NULL));
    pr("bounds0", CTLineGetBoundsWithOptions(l, 0));
    pr("bounds1", CTLineGetBoundsWithOptions(l, kCTLineBoundsExcludeTypographicLeading));
    CFAttributedStringRef e = astr("\xe2\x80\xa6", f, NULL);
    CTLineRef tok = CTLineCreateWithAttributedString(e);
    for (int t = 0; t < 3; t++) {
        CTLineRef tl = CTLineCreateTruncatedLine(l, w * 0.6, (CTLineTruncationType)t, tok);
        printf("trunc %d ", t);
        if (tl) { line_print(tl); CFRelease(tl); } else printf("null\n");
    }
    CTLineRef j = CTLineCreateJustifiedLine(l, 1, w + 40);
    printf("justified ");
    if (j) { line_print(j); CFRelease(j); } else printf("null\n");
    CFRelease(tok);
    CFRelease(e);
    CFRelease(l);
    CFRelease(a);
}

static void justify_report(void)
{
    CTFontRef serif = load("source-serif-4/SourceSerif4-Regular.ttf", 18), big = load("source-serif-4/SourceSerif4-Regular.ttf", 36),
              sans = load("inter/Inter-Regular.ttf", 13);
    const struct { CTFontRef f; const char *text; double extra; } c[] = {
        { serif, "xx xx xx", 2 }, { serif, "xx xx xx", 18 }, { serif, "xx xx xx", 30 }, { serif, "xx xx xx", 100 },
        { serif, "xx xx xx", -5 }, { serif, "xx xx xx", -20 }, { big, "xx xx", 40 }, { big, "xx xx", 100 }, { sans, "xx xx", 40 },
        { serif, "xx", 40 }, { serif, "x x", 40 }, { serif, "office fit", 20 }, { serif, "office fit", 100 }, { serif, "xx  xx", 40 },
        { serif, " xx xx  ", 40 }, { serif, "a.b, c-d\te f", 40 }, { serif, "xx\xc2\xa0xx xx", 40 }, { serif, "x\xcc\x81y zz", 40 },
    };
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        CTLineRef l = CTLineCreateWithAttributedString(astr(c[i].text, c[i].f, NULL));
        CTLineRef j = CTLineCreateJustifiedLine(l, 1, CTLineGetTypographicBounds(l, NULL, NULL, NULL) + c[i].extra);
        printf("## justify %u %+.0f\n", i, c[i].extra);
        if (j) { line_print(j); CFRelease(j); } else printf("null\n");
        CFRelease(l);
    }
}

static CFDictionaryRef one(CFStringRef k, CFTypeRef v);
static void glyphinfo_report(void)
{
    CTFontRef f = load("source-serif-4/SourceSerif4-Regular.ttf", 18);
    const struct { const char *text, *base; int loc, len; } c[] = {
        { "office", "f", 1, 1 }, { "office", "ff", 1, 2 }, { "office", "ffi", 1, 3 }, { "office", "x", 1, 1 }, { "office", "office", 0, 6 },
        { "office", "f", 0, 6 }, { "AVAV", "AV", 0, 4 }, { "AVAV", "AVAV", 0, 4 }, { "abab", "ab", 0, 4 },
    };
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        CFMutableAttributedStringRef a = CFAttributedStringCreateMutableCopy(NULL, 0, astr(c[i].text, f, NULL));
        CTGlyphInfoRef g = CTGlyphInfoCreateWithGlyph(40, f, S(c[i].base));
        CFAttributedStringSetAttribute(a, CFRangeMake(c[i].loc, c[i].len), kCTGlyphInfoAttributeName, g);
        CTLineRef l = CTLineCreateWithAttributedString(a);
        printf("## glyphinfo %u\n", i);
        line_print(l);
        CFRelease(l);
        CFRelease(g);
        CFRelease(a);
    }
}
static CFDictionaryRef one(CFStringRef k, CFTypeRef v)
{
    return CFDictionaryCreate(NULL, (const void **)&k, &v, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

static void frame_report(const char *tag, CFAttributedStringRef a, CGFloat width, CGFloat height)
{
    CTFramesetterRef fs = CTFramesetterCreateWithAttributedString(a);
    CFRange fit;
    CGSize sz = CTFramesetterSuggestFrameSizeWithConstraints(fs, CFRangeMake(0, 0), NULL, CGSizeMake(width, height), &fit);
    printf("## frame %s %.0f x %.0f\nsuggest %.4f %.4f fit=%ld,%ld\n", tag, N(width), N(height), N(sz.width), N(sz.height), (long)fit.location, (long)fit.length);
    CGPathRef p = CGPathCreateWithRect(CGRectMake(10, 20, width, height), NULL);
    CTFrameRef fr = CTFramesetterCreateFrame(fs, CFRangeMake(0, 0), p, NULL);
    CFArrayRef lines = CTFrameGetLines(fr);
    CFRange v = CTFrameGetVisibleStringRange(fr), r = CTFrameGetStringRange(fr);
    printf("lines=%ld visible=%ld,%ld range=%ld,%ld\n", (long)CFArrayGetCount(lines), (long)v.location, (long)v.length, (long)r.location, (long)r.length);
    CGPoint o[64];
    CFIndex n = CFArrayGetCount(lines);
    if (n > 64) n = 64;
    CTFrameGetLineOrigins(fr, CFRangeMake(0, n), o);
    for (CFIndex i = 0; i < n; i++) {
        CTLineRef l = CFArrayGetValueAtIndex(lines, i);
        CFRange lr = CTLineGetStringRange(l);
        CGFloat as, ds, ld;
        double w = CTLineGetTypographicBounds(l, &as, &ds, &ld);
        printf("l %ld origin=%.4f,%.4f range=%ld,%ld w=%.4f a=%.4f d=%.4f\n", (long)i, N(o[i].x), N(o[i].y), (long)lr.location, (long)lr.length, w, N(as), N(ds));
    }
    CFRelease(fr);
    CGPathRelease(p);
    CFRelease(fs);
}

static const char *const lorem = "The quick brown fox jumps over the lazy dog. Pack my box with five dozen liquor jugs!\n"
                                 "Second paragraph: supercalifragilisticexpialidocious, well-known hyphen-ated words and   spaces.\n\nLast.";

static void frames(void)
{
    CTFontRef f = load("source-serif-4/SourceSerif4-Regular.ttf", 14);
    CFAttributedStringRef a = astr(lorem, f, NULL);
    frame_report("plain", a, 200, 1000);
    frame_report("narrow", a, 70, 1000);
    frame_report("short", a, 200, 60);
    CFRelease(a);
    static const char *const al[] = { "left", "right", "center", "justified", "natural" };
    for (int i = 0; i < 5; i++) {
        CTTextAlignment x = (CTTextAlignment)i;
        CGFloat first = 24, head = 8, tail = -12, spacing = 3, para = 7;
        CTParagraphStyleSetting s[] = {
            { kCTParagraphStyleSpecifierAlignment, sizeof x, &x }, { kCTParagraphStyleSpecifierFirstLineHeadIndent, sizeof first, &first },
            { kCTParagraphStyleSpecifierHeadIndent, sizeof head, &head }, { kCTParagraphStyleSpecifierTailIndent, sizeof tail, &tail },
            { kCTParagraphStyleSpecifierLineSpacingAdjustment, sizeof spacing, &spacing }, { kCTParagraphStyleSpecifierParagraphSpacing, sizeof para, &para },
        };
        CTParagraphStyleRef ps_ = CTParagraphStyleCreate(s, 6);
        CFDictionaryRef d = one(kCTParagraphStyleAttributeName, ps_);
        a = astr(lorem, f, d);
        frame_report(al[i], a, 220, 1000);
        CFRelease(a);
        CFRelease(d);
        CFRelease(ps_);
    }
    CTLineBreakMode modes[] = { kCTLineBreakByCharWrapping, kCTLineBreakByClipping, kCTLineBreakByTruncatingTail };
    for (int i = 0; i < 3; i++) {
        CTParagraphStyleSetting s = { kCTParagraphStyleSpecifierLineBreakMode, sizeof modes[i], &modes[i] };
        CTParagraphStyleRef ps_ = CTParagraphStyleCreate(&s, 1);
        CFDictionaryRef d = one(kCTParagraphStyleAttributeName, ps_);
        a = astr(lorem, f, d);
        char tag[16];
        snprintf(tag, sizeof tag, "mode%d", (int)modes[i]);
        frame_report(tag, a, 120, 1000);
        CFRelease(a);
        CFRelease(d);
        CFRelease(ps_);
    }
    CFRelease(f);
}

static void system_report(void)
{
    static const char *const names[] = { "Helvetica", "Helvetica-Bold", "Helvetica Neue", "Times New Roman", "Times", "Menlo", "Courier", "Arial", "Geneva", "Monaco", "Lucida Grande", "NoSuchFontAnywhere", "Helvetica Bold Oblique" };
    for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++) {
        CFStringRef n = S(names[i]), s;
        CTFontRef f = CTFontCreateWithName(n, 13, NULL);
        printf("## name %s\n", names[i]);
        ps("ps", s = CTFontCopyPostScriptName(f)); CFRelease(s);
        printf("asc=%.4f desc=%.4f lead=%.4f cap=%.4f x=%.4f glyphs=%ld traits=%#x\n", N(CTFontGetAscent(f)), N(CTFontGetDescent(f)), N(CTFontGetLeading(f)), N(CTFontGetCapHeight(f)), N(CTFontGetXHeight(f)), (long)CTFontGetGlyphCount(f), (unsigned)CTFontGetSymbolicTraits(f));
        CFAttributedStringRef a = astr("AVATAR fi To 12", f, NULL);
        CTLineRef l = CTLineCreateWithAttributedString(a);
        line_print(l);
        CFRelease(l);
        CFRelease(a);
        CFRelease(f);
        CFRelease(n);
    }
    for (int t = 0; t <= 27; t++) {
        CTFontRef f = CTFontCreateUIFontForLanguage((CTFontUIFontType)t, 0, NULL);
        CFStringRef s;
        printf("## ui %d\n", t);
        ps("ps", s = CTFontCopyPostScriptName(f)); CFRelease(s);
        printf("size=%.2f asc=%.4f desc=%.4f lead=%.4f cap=%.4f x=%.4f\n", N(CTFontGetSize(f)), N(CTFontGetAscent(f)), N(CTFontGetDescent(f)), N(CTFontGetLeading(f)), N(CTFontGetCapHeight(f)), N(CTFontGetXHeight(f)));
        CFAttributedStringRef a = astr("Save As… 100%", f, NULL);
        CTLineRef l = CTLineCreateWithAttributedString(a);
        printf("width=%.4f\n", CTLineGetTypographicBounds(l, NULL, NULL, NULL));
        CFRelease(l);
        CFRelease(a);
        CFRelease(f);
    }
}

/* the calls of src/CTExtra.c that have an answer independent of Apple's own fonts */
extern bool CTFontGetLanguageAwareOutsets(CTFontRef, CGFloat *, CGFloat *, CGFloat *, CGFloat *);
extern bool CTFontHasExuberatedLineHeight(CTFontRef);
extern CGFloat CTFontGetWeight(CTFontRef);
extern bool CTIsExuberatedLanguage(CFStringRef);
extern bool CTFontGetClippingMetrics(CTFontRef, CGFloat *, CGFloat *);
extern CFCharacterSetRef CTFontCopySystemUIFontExcessiveLineHeightCharacterSet(void);
extern CGFloat CTFontDescriptorGetTextStyleSize(CFStringRef, CFTypeRef, uint32_t, CGFloat *, CGFloat *);
extern CTFontDescriptorRef CTFontDescriptorCreateWithTextStyle(CFStringRef, CFStringRef, CFStringRef);
extern const CFStringRef kCTUIFontTextStyleBody, kCTUIFontTextStyleHeadline, kCTUIFontTextStyleTitle1, kCTUIFontTextStyleCaption2, kCTUIFontTextStyleShortBody;

/* truncation that asks for its token, glyph strings, localized names */
typedef CTRunRef (*token_cb)(CTLineRef, CFIndex, CFIndex, CFDictionaryRef, void *);
extern CTLineRef CTLineCreateTruncatedLineWithTokenCallback(CTLineRef, double, CTLineTruncationType, token_cb, void *);
extern CTLineRef CTLineCreateTruncatedLineWithTokenHandler(CTLineRef, double, CTLineTruncationType, CTRunRef (^)(CTLineRef, CFRange *, CFDictionaryRef));
extern CGFloat CTFontGetDefaultAscent(CTFontRef);
extern CFStringRef CTFontCopyStringForGlyph(CTFontRef, CGGlyph);
extern CFStringRef CTFontCopyLocalizedNameByIDWithLanguages(CTFontRef, uint16_t, CFArrayRef, CFStringRef *);
static CTRunRef token_run;
static CTRunRef ask_token(CTLineRef line, CFIndex at, CFIndex len, CFDictionaryRef attrs, void *info)
{
    printf("ask %ld %ld attrs %d info %d\n", (long)at, (long)len, attrs ? (int)CFDictionaryGetCount(attrs) : -1, *(int *)info);
    CFRetain(token_run);
    return token_run;
}
static void cut_report(const char *tag, CTLineRef l)
{
    if (!l) { printf("%s none\n", tag); return; }
    printf("%s width %.3f glyphs %ld runs", tag, N(CTLineGetTypographicBounds(l, 0, 0, 0)), (long)CTLineGetGlyphCount(l));
    CFArrayRef a = CTLineGetGlyphRuns(l);
    for (CFIndex i = 0; i < CFArrayGetCount(a); i++) {
        CFRange r = CTRunGetStringRange(CFArrayGetValueAtIndex(a, i));
        printf(" %ld+%ld", (long)r.location, (long)r.length);
    }
    printf("\n");
    CFRelease(l);
}
static void asking_report(void)
{
    CTFontRef f = load("inter/Inter-Regular.ttf", 12);
    const void *k[] = { kCTFontAttributeName }, *v[] = { f };
    CFDictionaryRef d = CFDictionaryCreate(0, k, v, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTLineRef l = CTLineCreateWithAttributedString(CFAttributedStringCreate(0, CFSTR("The quick brown fox jumps over"), d));
    CTLineRef dots = CTLineCreateWithAttributedString(CFAttributedStringCreate(0, CFSTR("..."), d));
    token_run = CFArrayGetValueAtIndex(CTLineGetGlyphRuns(dots), 0);
    static const double w[] = { 1000, 100, 50, 12, 10.4, 10.3, 8, 4, 0 };
    int info = 42;
    char tag[48];
    for (int t = 0; t < 3; t++)
        for (int i = 0; i < 9; i++) {
            snprintf(tag, sizeof tag, "cut%d w%g", t, w[i]);
            cut_report(tag, CTLineCreateTruncatedLineWithTokenCallback(l, w[i], (CTLineTruncationType)t, ask_token, &info));
        }
    cut_report("cut nocallback", CTLineCreateTruncatedLineWithTokenCallback(l, 100, (CTLineTruncationType)1, NULL, NULL));
    cut_report("cut handler", CTLineCreateTruncatedLineWithTokenHandler(l, 100, (CTLineTruncationType)1, ^CTRunRef(CTLineRef line, CFRange *r, CFDictionaryRef a) {
        printf("handler %ld %ld same %d\n", (long)r->location, (long)r->length, line == l);
        CFRetain(token_run);
        return token_run;
    }));
    for (int t = 0; t < 3; t++)
        for (int i = 0; i < 9; i++) {
            snprintf(tag, sizeof tag, "cut%d notoken w%g", t, w[i]);
            cut_report(tag, CTLineCreateTruncatedLineWithTokenHandler(l, w[i], (CTLineTruncationType)t, ^CTRunRef(CTLineRef line, CFRange *r, CFDictionaryRef a) {
                printf("handler %ld %ld\n", (long)r->location, (long)r->length);
                return NULL;
            }));
        }
    printf("defascent %.4f\n", N(CTFontGetDefaultAscent(f)));
    static const UniChar ch[] = { 'A', 'f', '1', ' ', 0x5d0 };
    CGGlyph g[5];
    CTFontGetGlyphsForCharacters(f, ch, g, 5);
    for (int i = 0; i < 5; i++) {
        CFStringRef s = CTFontCopyStringForGlyph(f, g[i]);
        printf("glyphstring %d %d", g[i], s ? (int)CFStringGetLength(s) : -1);
        for (CFIndex j = 0; s && j < CFStringGetLength(s); j++) printf(" %04x", CFStringGetCharacterAtIndex(s, j));
        printf("\n");
    }
    CTFontRef he = load("noto-sans-hebrew/NotoSansHebrew-Regular.ttf", 12);
    const void *langs[] = { CFSTR("he"), CFSTR("en") };
    CFArrayRef la = CFArrayCreate(0, langs, 2, &kCFTypeArrayCallBacks);
    for (int i = 0; i < 2; i++)
        for (int id = 1; id < 8; id++) {
            if (id == 2) continue;   /* Apple translates the style name from a table of its own */
            CFStringRef lang = NULL, s = CTFontCopyLocalizedNameByIDWithLanguages(i ? he : f, (uint16_t)id, la, &lang);
            char b[512] = "-", c[32] = "-";
            if (s) CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8);
            if (lang) CFStringGetCString(lang, c, sizeof c, kCFStringEncodingUTF8);
            printf("name %d %d %s | %s\n", i, id, b, c);
        }
}

/* glyph info, descriptor names, collection attributes, font scope */
extern CFStringRef CTFontDescriptorCopyName(CTFontDescriptorRef, CFStringRef);
extern CFDictionaryRef CTFontCollectionCopyAttributes(CTFontCollectionRef);
extern void CTFontCollectionSetAttributes(CTFontCollectionRef, CFDictionaryRef);
extern CFArrayRef CTFontCollectionCreateMatchingFontDescriptorsWithOptions(CTFontCollectionRef, CFDictionaryRef);
static void print_count(const char *tag, CFTypeRef a, int dict)
{
    printf("%s %d\n", tag, a ? (int)(dict ? CFDictionaryGetCount(a) : CFArrayGetCount(a)) : -1);
}
static void objects_report(void)
{
    CTFontRef f = load("inter/Inter-Regular.ttf", 12);
    CGGlyph g;
    UniChar c = 'A';
    CTFontGetGlyphsForCharacters(f, &c, &g, 1);
    CTGlyphInfoRef gi = CTGlyphInfoCreateWithGlyph(g, f, CFSTR("xyz"));
    printf("glyphinfo %d name %d coll %d cid %d glyph %d\n", gi != 0, CTGlyphInfoGetGlyphName(gi) != 0,
           (int)CTGlyphInfoGetCharacterCollection(gi), CTGlyphInfoGetCharacterIdentifier(gi), CTGlyphInfoGetGlyph(gi));
    printf("glyphinfo out of range %d nofont %d nostring %d\n", CTGlyphInfoCreateWithGlyph(60000, f, CFSTR("x")) != 0,
           CTGlyphInfoCreateWithGlyph(g, NULL, CFSTR("x")) != 0, CTGlyphInfoCreateWithGlyph(g, f, NULL) != 0);
    CTFontDescriptorRef d = CTFontCopyFontDescriptor(f);
    const CFStringRef keys[] = { kCTFontFamilyNameKey, kCTFontFullNameKey, kCTFontPostScriptNameKey, kCTFontStyleNameKey,
                                 kCTFontCopyrightNameKey, CFSTR("nope") };
    for (int i = 0; i < 6; i++) {
        CFStringRef s = CTFontDescriptorCopyName(d, keys[i]);
        char b[512] = "-";
        if (s) CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8);
        printf("descname %d %s\n", i, b);
    }
    const void *qs[] = { d };
    CFArrayRef q = CFArrayCreate(0, qs, 1, &kCFTypeArrayCallBacks);
    const void *k[] = { kCTFontCollectionRemoveDuplicatesOption }, *v[] = { kCFBooleanTrue };
    CFDictionaryRef opts = CFDictionaryCreate(0, k, v, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTFontCollectionRef col = CTFontCollectionCreateWithFontDescriptors(q, opts);
    print_count("attrs created", CTFontCollectionCopyAttributes(col), 1);
    CTMutableFontCollectionRef m = CTFontCollectionCreateMutableCopy(col);
    CTFontCollectionSetAttributes(m, opts);
    print_count("attrs set", CTFontCollectionCopyAttributes(m), 1);
    print_count("attrs original", CTFontCollectionCopyAttributes(col), 1);
    CTFontCollectionSetAttributes(m, NULL);
    print_count("attrs cleared", CTFontCollectionCopyAttributes(m), 1);
    print_count("match nooptions", CTFontCollectionCreateMatchingFontDescriptorsWithOptions(col, NULL), 0);
    CFURLRef u = CTFontCopyAttribute(f, kCTFontURLAttribute);
    printf("scope %d\n", (int)CTFontManagerGetScopeForURL(u));
    printf("scope none %d\n", (int)CTFontManagerGetScopeForURL(CFURLCreateWithFileSystemPath(0, CFSTR("/nonexist.ttf"), 0, 0)));
}

static void extra_report(void)
{
    static const char *const files[] = { "inter/Inter-Regular.ttf", "inter/InterVariable.ttf", "source-serif-4/SourceSerif4-Regular.ttf", "noto-sans-arabic/NotoSansArabic-Regular.ttf" };
    for (unsigned i = 0; i < 4; i++) {
        CTFontRef f = load(files[i], 20);
        printf("## extra %s\n", files[i]);
        CGFloat a = 0, b = 0, c = 0, d = 0;
        bool o = CTFontGetLanguageAwareOutsets(f, &a, &b, &c, &d);
        printf("outsets %d %.5f %.5f %.5f %.5f\n", o, N(a), N(b), N(c), N(d));
        o = CTFontGetClippingMetrics(f, &a, &b);
        printf("clip %d %.5f %.5f exub %d\n", o, N(a), N(b), CTFontHasExuberatedLineHeight(f));
        CFArrayRef axes = CTFontCopyVariationAxes(f);
        for (CFIndex k = 0; axes && k < CFArrayGetCount(axes); k++) {
            CFDictionaryRef x = CFArrayGetValueAtIndex(axes, k);
            double v[4] = { 0 };
            CFStringRef keys[4] = { kCTFontVariationAxisIdentifierKey, kCTFontVariationAxisMinimumValueKey, kCTFontVariationAxisDefaultValueKey, kCTFontVariationAxisMaximumValueKey };
            for (int j = 0; j < 4; j++) CFNumberGetValue(CFDictionaryGetValue(x, keys[j]), kCFNumberDoubleType, &v[j]);
            printf("axis %.0f %.3f %.3f %.3f ", v[0], v[1], v[2], v[3]);
            ps("name", CFDictionaryGetValue(x, kCTFontVariationAxisNameKey));
        }
        CFDictionaryRef var = CTFontCopyVariation(f);
        printf("variation=%ld features=%d table=%d,%d\n", var ? (long)CFDictionaryGetCount(var) : -1L, CTFontCopyFeatureSettings(f) != NULL,
               CTFontHasTable(f, 'GSUB'), CTFontHasTable(f, 'zzzz'));
        CFAttributedStringRef s = astr("office AV", f, NULL);
        CTLineRef l = CTLineCreateWithAttributedString(s);
        CTLineEnumerateCaretOffsets(l, ^(double off, CFIndex at, bool leading, bool *stop) { printf("caret %.4f %ld %d\n", off, (long)at, leading); });
        CGGlyph g[4];
        CTFontGetGlyphsForCharacters(f, (const UniChar[]){ 'H', 'i', '.', 'W' }, g, 4);
        CGSize t[4];
        CTFontGetVerticalTranslationsForGlyphs(f, g, t, 4);
        for (int k = 0; k < 4; k++) printf("vert %.4f %.4f\n", N(t[k].width), N(t[k].height));
    }
    printf("## extra emoji\n");
    const double sizes[] = { 8, 12, 13, 17, 20, 24, 26, 48 };
    for (int i = 0; i < 8; i++) {
        CTFontRef f = CTFontCreateWithName(CFSTR("AppleColorEmoji"), sizes[i], NULL);
        CGGlyph g[2];
        CTFontGetGlyphsForCharacters(f, (const UniChar[]){ 0xd83d, 0xde00 }, g, 2);
        CGSize a;
        CTFontGetAdvancesForGlyphs(f, kCTFontOrientationHorizontal, g, &a, 1);
        CTLineRef l = CTLineCreateWithAttributedString(astr("\xf0\x9f\x98\x80", f, NULL));
        printf("emoji %.0f adv %.4f line %.4f asc %.4f\n", sizes[i], N(a.width), N(CTLineGetTypographicBounds(l, NULL, NULL, NULL)), N(CTFontGetAscent(f)));
        CGRect r = CTFontGetBoundingRectsForGlyphs(f, kCTFontOrientationHorizontal, g, NULL, 1);
        pr("emoji box", r);
    }
    printf("## extra text styles\n");
    const CFStringRef styles[] = { kCTUIFontTextStyleBody, kCTUIFontTextStyleHeadline, kCTUIFontTextStyleTitle1, kCTUIFontTextStyleCaption2, kCTUIFontTextStyleShortBody };
    for (int i = 0; i < 5; i++) {
        CGFloat w = 0, lh = 0, size = CTFontDescriptorGetTextStyleSize(styles[i], NULL, 3, &w, &lh);
        printf("style %.2f %.3f %.2f\n", N(size), N(w), N(lh));
        CTFontRef f = CTFontCreateWithFontDescriptor(CTFontDescriptorCreateWithTextStyle(styles[i], NULL, NULL), 0, NULL);
        printf("font size %.2f weight %.3f lead %.4f\n", N(CTFontGetSize(f)), N(CTFontGetWeight(f)), N(CTFontGetLeading(f)));
    }
    static const char *const langs[] = { "en", "ar", "th", "ja", "vi", "he", "my", "zh-Hans", "ur" };
    for (int i = 0; i < 9; i++) printf("exuberated %s %d\n", langs[i], CTIsExuberatedLanguage(S(langs[i])));
    CFCharacterSetRef set = CTFontCopySystemUIFontExcessiveLineHeightCharacterSet();
    long members = 0, sum = 0;
    for (long c = 0; c < 0x20000; c++) if (CFCharacterSetIsLongCharacterMember(set, c)) { members++; sum += c; }
    printf("excessive %ld %ld\n", members, sum);
}

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    setvbuf(stdout, NULL, _IOLBF, 0);
    dir = argv[2];
    const char *sec = argv[1];
    if (!strcmp(sec, "font")) {
        static const char *const files[] = { "inter/Inter-Regular.ttf", "inter/Inter-BoldItalic.ttf", "source-serif-4/SourceSerif4-Regular.ttf", "jetbrains-mono/JetBrainsMono-Regular.ttf", "inter/InterVariable.ttf" };
        for (unsigned i = 0; i < 5; i++) { font_report(files[i], 12); font_report(files[i], 17.5); }
    } else if (!strcmp(sec, "line")) {
        CTFontRef f = load("source-serif-4/SourceSerif4-Regular.ttf", 18), in = load("inter/Inter-Regular.ttf", 13), m = load("jetbrains-mono/JetBrainsMono-Regular.ttf", 11);
        line_report("kern", "AVATAR To. Ya", f, NULL);
        line_report("lig", "office fluffy 1/2", f, NULL);
        line_report("inter", "Hello, World -> != 10:30", in, NULL);
        line_report("mono", "a->b != c", m, NULL);
        line_report("ws", "trailing   ", f, NULL);
        line_report("tab", "a\tbb\tc", f, NULL);
        line_report("nl", "one\n", f, NULL);
        line_report("combining", "e\xcc\x81 a\xcc\x8a x\xcc\x81y", f, NULL);
        line_report("empty", "", f, NULL);
        line_report("para", "Second paragraph: ", f, NULL);
        line_report("quick", "The quick brown f", f, NULL);
        line_report("words", "well-known hyphen-ated words and supercalifragilisticexpialidocious,", f, NULL);
        double k = 2;
        CFNumberRef n = CFNumberCreate(NULL, kCFNumberDoubleType, &k);
        CFDictionaryRef d = one(kCTKernAttributeName, n);
        line_report("kern2", "office AV", f, d);
        k = 0;
        CFNumberRef z = CFNumberCreate(NULL, kCFNumberDoubleType, &k);
        CFDictionaryRef d0 = one(kCTKernAttributeName, z), l0 = one(kCTLigatureAttributeName, z);
        line_report("kern0", "office AV", f, d0);
        line_report("lig0", "office AV", f, l0);
    } else if (!strcmp(sec, "rtl")) {
        CTFontRef h = load("noto-sans-hebrew/NotoSansHebrew-Regular.ttf", 15), a = load("noto-sans-arabic/NotoSansArabic-Regular.ttf", 15), d = load("noto-sans-devanagari/NotoSansDevanagari-Regular.ttf", 15);
        line_report("hebrew", "\xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d \xd7\xa2\xd7\x95\xd7\x9c\xd7\x9d", h, NULL);
        line_report("arabic", "\xd8\xa7\xd9\x84\xd8\xb3\xd9\x84\xd8\xa7\xd9\x85 \xd8\xb9\xd9\x84\xd9\x8a\xd9\x83\xd9\x85", a, NULL);
        line_report("mixed-he", "abc \xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d 123 def", h, NULL);
        line_report("mixed-rtl", "\xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d abc 123 \xd7\x90", h, NULL);
        line_report("devanagari", "\xe0\xa4\xa8\xe0\xa4\xae\xe0\xa4\xb8\xe0\xa5\x8d\xe0\xa4\xa4\xe0\xa5\x87 \xe0\xa4\xb9\xe0\xa4\xbf\xe0\xa4\x82\xe0\xa4\xa6\xe0\xa5\x80", d, NULL);
    } else if (!strcmp(sec, "frame")) frames();
    else if (!strcmp(sec, "justify")) justify_report();
    else if (!strcmp(sec, "glyphinfo")) glyphinfo_report();
    else if (!strcmp(sec, "system")) system_report();
    else if (!strcmp(sec, "extra")) extra_report();
    else if (!strcmp(sec, "asking")) asking_report();
    else if (!strcmp(sec, "objects")) objects_report();
    else return 2;
    return 0;
}
