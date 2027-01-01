/* CoreText of pearOS: the calls programs import besides the basic ones: line heights, text styles, outsets,
 * variation axes, collections, matching and small queries.  The private ones have no public header: their
 * signatures are WebKit's (CoreTextSPI.h) or were read from the call they forward to.  BSD-2-Clause. */
#include <limits.h>
#include <unistd.h>
#include <dispatch/dispatch.h>
#include <Block.h>
#include "ct_int.h"
#include "CTStyleData.h"

CGFloat CTFontGetWeight(CTFontRef font);

#define N_STYLES (int)(sizeof text_styles / sizeof text_styles[0])
#define USAGE CFSTR("NSCTFontUIUsageAttribute")

static CFStringRef cfstr(const char *s) { return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8); }
static void set_num(CFMutableDictionaryRef d, CFStringRef k, double v)
{
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberDoubleType, &v);
    CFDictionarySetValue(d, k, n);
    CFRelease(n);
}
static CFMutableDictionaryRef dict(void)
{
    return CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

static int style_of(CFTypeRef name)
{
    char b[64];
    if (!name || CFGetTypeID(name) != CFStringGetTypeID() || !CFStringGetCString(name, b, sizeof b, kCFStringEncodingUTF8)) return -1;
    for (int i = 0; i < N_STYLES; i++) if (!strcmp(b, text_styles[i].style)) return i;
    return -1;
}

/* a font made for a text style gets that style's line height */
void ct_text_style_metrics(struct __CTFont *f)
{
    int i = f->attrs ? style_of(CFDictionaryGetValue(f->attrs, USAGE)) : -1;
    if (i >= 0 && f->size == text_styles[i].size) f->leading = text_styles[i].line - f->ascent - f->descent;
}

CGFloat CTFontDescriptorGetTextStyleSize(CFStringRef style, CFTypeRef sizeCategory, uint32_t platform, CGFloat *weight, CGFloat *lineSpacing)
{
    int i = style_of(style);
    if (weight) *weight = i < 0 ? 0 : text_styles[i].weight;
    if (lineSpacing) *lineSpacing = i < 0 ? 0 : text_styles[i].line;
    return i < 0 ? 0 : text_styles[i].size;
}

CTFontDescriptorRef CTFontDescriptorCreateWithTextStyleAndAttributes(CFStringRef style, CFStringRef sizeCategory, CFDictionaryRef attributes)
{
    int i = style_of(style);
    if (i < 0) return NULL;
    CTFontRef system = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 0, NULL);
    if (!system) return NULL;
    double t = text_styles[i].trait;
    int weight = t >= 0.61 ? 900 : t >= 0.5 ? 800 : t >= 0.39 ? 700 : t >= 0.29 ? 600 : t >= 0.2 ? 500 : 400;
    ct_face *face = ct_face_by_family(system->face->family, weight, text_styles[i].italic);
    if (!face) face = system->face;
    CFMutableDictionaryRef d = attributes ? CFDictionaryCreateMutableCopy(NULL, 0, attributes) : dict();
    CFStringRef name = cfstr(text_styles[i].name), usage = cfstr(text_styles[i].style);
    CFDictionarySetValue(d, kCTFontNameAttribute, name);
    CFDictionarySetValue(d, USAGE, usage);
    set_num(d, kCTFontSizeAttribute, text_styles[i].size);
    CTFontDescriptorRef r = ct_desc_new(d, face);
    CFRelease(d);
    CFRelease(name);
    CFRelease(usage);
    CFRelease(system);
    return r;
}
CTFontDescriptorRef CTFontDescriptorCreateWithTextStyle(CFStringRef style, CFStringRef sizeCategory, CFStringRef language)
{
    return CTFontDescriptorCreateWithTextStyleAndAttributes(style, sizeCategory, NULL);
}

CTFontDescriptorRef CTFontDescriptorCreateForUIType(CTFontUIFontType type, CGFloat size, CFStringRef language)
{
    CTFontRef f = CTFontCreateUIFontForLanguage(type, size, language);
    if (!f) return NULL;
    CTFontDescriptorRef r = CTFontCopyFontDescriptor(f);
    CFRelease(f);
    return r;
}

CFStringRef CTFontGetTextStyle(CTFontRef font)
{
    if (!font) return NULL;
    CFStringRef u = font->attrs ? CFDictionaryGetValue(font->attrs, USAGE) : NULL;
    if (u) return u;
    int t = font->ui_type;
    if (t < 2) return NULL;
    return t == 3 || t == 5 || t == 7 || t == 15 || t == 18 || t == 20 ? CFSTR("CTFontEmphasizedUsage") : CFSTR("CTFontRegularUsage");
}

static int system_face(const ct_face *f) { return f && CFStringHasPrefix(f->ps, CFSTR(".SF")); }
bool CTFontIsSystemUIFont(CTFontRef font) { return font && system_face(font->face); }
bool CTFontDescriptorIsSystemUIFont(CTFontDescriptorRef d) { return d && system_face(ct_desc_resolve(d)); }
bool CTFontIsTextStyleFont(CTFontRef font)
{
    return font && font->attrs && style_of(CFDictionaryGetValue(font->attrs, USAGE)) >= 0;
}

/* ---- tall scripts ---- */
bool CTIsExuberatedLanguage(CFStringRef language)
{
    static const char *const list[] = { "ar", "as", "bn", "bo", "dz", "fa", "gu", "hi", "hy", "km", "kn", "ks", "lo", "ml", "mni", "mr", "my",
                                        "ne", "or", "pa", "ps", "sa", "sd", "si", "ta", "te", "th", "ug", "ur", "vi" };
    char b[16];
    if (!language || !CFStringGetLength(language)) return false;
    CFStringGetCString(language, b, sizeof b, kCFStringEncodingUTF8);
    b[strcspn(b, "-_")] = 0;
    for (unsigned i = 0; i < sizeof list / sizeof list[0]; i++) if (!strcmp(b, list[i])) return true;
    return false;
}
/* true only without a font, for the user's language: no font answered true on the Mac */
bool CTFontHasExuberatedLineHeight(CTFontRef font)
{
    if (font) return false;
    CFArrayRef l = CFLocaleCopyPreferredLanguages();
    bool r = l && CFArrayGetCount(l) && CTIsExuberatedLanguage(CFArrayGetValueAtIndex(l, 0));
    if (l) CFRelease(l);
    return r;
}

CFCharacterSetRef CTFontCopySystemUIFontExcessiveLineHeightCharacterSet(void)
{
    static dispatch_once_t once;
    static CFMutableCharacterSetRef set;
    dispatch_once(&once, ^{
        set = CFCharacterSetCreateMutable(NULL);
        for (unsigned i = 0; i < sizeof excessive_ranges / sizeof excessive_ranges[0]; i++)
            CFCharacterSetAddCharactersInRange(set, CFRangeMake(excessive_ranges[i][0], excessive_ranges[i][1] - excessive_ranges[i][0] + 1));
    });
    return CFRetain(set);
}

/* The room a line needs around it for any script.  Fonts Apple does not list by name get these figures, by weight
 * alone (thousandths of the size; measured on macOS 26.7.2 with Inter's instances). */
bool CTFontGetLanguageAwareOutsetsForLanguage(CTFontRef font, CGFloat *top, CGFloat *left, CGFloat *bottom, CGFloat *right, CFStringRef language)
{
    static const struct { double above, top, left, bottom, right; } t[] = {
        { -9,    174.317, 136.720, 104.001, 275.064 }, { -0.5,  181.154, 136.720, 105.001, 278.063 },
        { -0.1,  186.524, 142.579, 112.001, 282.064 }, { 0.25,  199.545, 142.579, 132.001, 286.064 },
        { 0.35,  204.753, 142.579, 143.001, 296.064 }, { 0.5,   212.565, 153.204, 159.001, 312.064 },
        { 0.61,  221.681, 144.204, 154.001, 307.064 },
    };
    if (!font || font->face->color) return false;
    double w = CTFontGetWeight(font), u = font->size / 1000;
    int i = 0;
    while (i < 6 && w > t[i + 1].above) i++;
    if (top) *top = t[i].top * u;
    if (left) *left = t[i].left * u;
    if (bottom) *bottom = t[i].bottom * u;
    if (right) *right = t[i].right * u;
    return true;
}
bool CTFontGetLanguageAwareOutsets(CTFontRef font, CGFloat *top, CGFloat *left, CGFloat *bottom, CGFloat *right)
{
    return CTFontGetLanguageAwareOutsetsForLanguage(font, top, left, bottom, right, NULL);
}

bool CTFontGetClippingMetrics(CTFontRef font, CGFloat *ascent, CGFloat *descent)
{
    if (!font) return false;
    hb_blob_t *b = hb_face_reference_table(font->face->face, HB_TAG('O', 'S', '/', '2'));
    unsigned n;
    const uint8_t *t = (const uint8_t *)hb_blob_get_data(b, &n);
    bool ok = n >= 78;
    if (ok && ascent) *ascent = (t[74] << 8 | t[75]) * font->size / font->upem;
    if (ok && descent) *descent = (t[76] << 8 | t[77]) * font->size / font->upem;
    hb_blob_destroy(b);
    return ok;
}

static CGFloat system_metric(CGFloat size, int descent)
{
    CTFontRef f = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, size, NULL);
    CGFloat r = f ? (descent ? f->descent : f->ascent) : 0;
    if (f) CFRelease(f);
    return r;
}
CGFloat CTFontGetAscentForSystemFontOfSize(CGFloat size) { return system_metric(size, 0); }
CGFloat CTFontGetDescentForSystemFontOfSize(CGFloat size) { return system_metric(size, 1); }

/* grades: our system fonts have no such axis, so the font stays as it is */
CTFontRef CTFontCreateCopyOfSystemUIFontWithGrade(CTFontRef font, uint32_t grade) { return font ? (CTFontRef)CFRetain(font) : NULL; }

/* ---- small queries ---- */
bool CTFontIsAppleColorEmoji(CTFontRef font) { return font && CFStringHasSuffix(font->face->ps, CFSTR("AppleColorEmoji")); }
bool CTFontIsVertical(CTFontRef font) { return false; }
bool CTFontShouldAntiAlias(CTFontRef font) { return true; }
CTFontRef CTFontCopyPhysicalFont(CTFontRef font) { return font ? (CTFontRef)CFRetain(font) : NULL; }
CGFloat CTFontGetWidth(CTFontRef font)
{
    CFDictionaryRef t = font ? CTFontCopyTraits(font) : NULL;
    double w = 0;
    if (t) { CFNumberRef n = CFDictionaryGetValue(t, kCTFontWidthTrait); if (n) CFNumberGetValue(n, kCFNumberDoubleType, &w); CFRelease(t); }
    return w;
}
CGFloat CTFontDescriptorGetWeight(CTFontDescriptorRef d)
{
    CFDictionaryRef t = d ? CTFontDescriptorCopyAttribute(d, kCTFontTraitsAttribute) : NULL;
    double w = 0;
    if (t) { CFNumberRef n = CFDictionaryGetValue(t, kCTFontWeightTrait); if (n) CFNumberGetValue(n, kCFNumberDoubleType, &w); CFRelease(t); }
    return w;
}
bool CTFontHasTable(CTFontRef font, CTFontTableTag tag)
{
    if (!font) return false;
    hb_blob_t *b = hb_face_reference_table(font->face->face, tag);
    bool r = hb_blob_get_length(b) != 0;
    hb_blob_destroy(b);
    return r;
}
CTFontUIFontType CTFontGetUIFontType(CTFontRef font) { return font ? (CTFontUIFontType)font->ui_type : kCTFontUIFontNone; }
CFStringEncoding CTFontGetStringEncoding(CTFontRef font) { return kCFStringEncodingMacRoman; }
CFArrayRef CTFontCopyFeatureSettings(CTFontRef font)
{
    CFArrayRef a = font && font->attrs ? CFDictionaryGetValue(font->attrs, kCTFontFeatureSettingsAttribute) : NULL;
    return a ? CFRetain(a) : NULL;
}
CFIndex CTFontGetLigatureCaretPositions(CTFontRef font, CGGlyph glyph, CGFloat positions[], CFIndex maxPositions)
{
    if (!font) return 0;
    unsigned want = positions && maxPositions > 0 ? (maxPositions > 32 ? 32 : (unsigned)maxPositions) : 0, got = want;
    hb_position_t c[32];
    unsigned total = hb_ot_layout_get_ligature_carets(font->hb, HB_DIRECTION_LTR, glyph, 0, &got, c);
    for (unsigned i = 0; want && i < got; i++) positions[i] = c[i] * font->scale;
    return total;
}

CTFontRef CTFontCreateForCharactersWithLanguage(CTFontRef font, const UniChar *characters, CFIndex length, CFStringRef language, CFIndex *covered)
{
    if (covered) *covered = 0;
    if (!font || !characters || length <= 0) return NULL;
    CFStringRef s = CFStringCreateWithCharacters(NULL, characters, length);
    CTFontRef r = CTFontCreateForStringWithLanguage(font, s, CFRangeMake(0, length), language);
    CFRelease(s);
    CFIndex i = 0;
    while (r && i < length) {
        hb_codepoint_t c = characters[i], g;
        int n = 1;
        if ((c & 0xfc00) == 0xd800 && i + 1 < length) { c = 0x10000 + ((c & 0x3ff) << 10) + (characters[i + 1] & 0x3ff); n = 2; }
        if (!hb_font_get_nominal_glyph(r->hb, c, &g)) break;
        i += n;
    }
    if (covered) *covered = i;
    return r;
}
CTFontRef CTFontCreateForCharacters(CTFontRef font, const UniChar *characters, CFIndex length, CFIndex *covered)
{
    return CTFontCreateForCharactersWithLanguage(font, characters, length, NULL, covered);
}

/* ---- variation axes ---- */
CFArrayRef CTFontCopyVariationAxes(CTFontRef font)
{
    if (!font || !hb_ot_var_has_data(font->face->face)) return NULL;
    CFMutableArrayRef r = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    unsigned total = hb_ot_var_get_axis_count(font->face->face);
    for (unsigned i = 0; i < total; i++) {
        hb_ot_var_axis_info_t a;
        unsigned one = 1;
        hb_ot_var_get_axis_infos(font->face->face, i, &one, &a);
        CFMutableDictionaryRef d = dict();
        long long tag = a.tag;
        CFNumberRef n = CFNumberCreate(NULL, kCFNumberLongLongType, &tag);
        CFDictionarySetValue(d, kCTFontVariationAxisIdentifierKey, n);
        CFRelease(n);
        set_num(d, kCTFontVariationAxisMinimumValueKey, a.min_value);
        set_num(d, kCTFontVariationAxisMaximumValueKey, a.max_value);
        set_num(d, kCTFontVariationAxisDefaultValueKey, a.default_value);
        CFStringRef name = ct_face_name(font->face, a.name_id);
        if (name) { CFDictionarySetValue(d, kCTFontVariationAxisNameKey, name); CFRelease(name); }
        if (a.flags & HB_OT_VAR_AXIS_FLAG_HIDDEN) CFDictionarySetValue(d, kCTFontVariationAxisHiddenKey, kCFBooleanTrue);
        CFArrayAppendValue(r, d);
        CFRelease(d);
    }
    return r;
}
/* the axes that are not at their default */
CFDictionaryRef CTFontCopyVariation(CTFontRef font)
{
    if (!font || !hb_ot_var_has_data(font->face->face)) return NULL;
    CFMutableDictionaryRef r = dict();
    unsigned n, total = hb_ot_var_get_axis_count(font->face->face);
    const float *v = hb_font_get_var_coords_design(font->hb, &n);
    for (unsigned i = 0; i < total && i < n; i++) {
        hb_ot_var_axis_info_t a;
        unsigned one = 1;
        hb_ot_var_get_axis_infos(font->face->face, i, &one, &a);
        if (v[i] == a.default_value) continue;
        long long tag = a.tag;
        CFNumberRef k = CFNumberCreate(NULL, kCFNumberLongLongType, &tag);
        set_num(r, (CFStringRef)k, v[i]);
        CFRelease(k);
    }
    return r;
}

/* ---- lines ---- */
CFIndex CTLineGetRunCount(CTLineRef line) { return line ? CFArrayGetCount(line->runs) : 0; }
CTRunRef CTLineGetRunAtIndex(CTLineRef line, CFIndex i)
{
    return line && i >= 0 && i < CFArrayGetCount(line->runs) ? CFArrayGetValueAtIndex(line->runs, i) : NULL;
}

/* both edges of every character, from left to right */
void CTLineEnumerateCaretOffsets(CTLineRef line, void (^block)(double offset, CFIndex charIndex, bool leadingEdge, bool *stop))
{
    if (!line || !block || !line->range.length) return;
    CFStringRef s = CFAttributedStringGetString(line->string);
    CFIndex end = line->range.location + line->range.length;
    typedef struct { double at; CFIndex index; bool leading; } edge;
    edge *e = malloc(sizeof *e * 2 * line->range.length);
    CFIndex n = 0;
    for (CFIndex i = line->range.location; i < end; ) {
        CFRange c = CFStringGetRangeOfComposedCharactersAtIndex(s, i);
        CFIndex next = c.location + c.length > i ? c.location + c.length : i + 1;
        double a = CTLineGetOffsetForStringIndex(line, i, NULL), b = next < end ? CTLineGetOffsetForStringIndex(line, next, NULL) : (line->rtl ? 0 : line->width);
        e[n++] = (edge){ a, i, true };
        e[n++] = (edge){ b, next - 1, false };
        i = next;
    }
    for (CFIndex i = 1; i < n; i++) {      /* stable: mostly sorted already */
        edge x = e[i];
        CFIndex k = i;
        while (k && e[k - 1].at > x.at) { e[k] = e[k - 1]; k--; }
        e[k] = x;
    }
    bool stop = false;
    for (CFIndex i = 0; i < n && !stop; i++) block(e[i].at, e[i].index, e[i].leading, &stop);
    free(e);
}

typedef const UniChar *(*ct_provide)(CFIndex index, CFIndex *count, CFDictionaryRef *attributes, void *refCon);
typedef void (*ct_dispose)(const UniChar *chars, void *refCon);
CTLineRef CTLineCreateWithUniCharProvider(ct_provide provide, ct_dispose dispose, void *refCon)
{
    if (!provide) return NULL;
    CFMutableAttributedStringRef a = CFAttributedStringCreateMutable(NULL, 0);
    CFIndex at = 0;
    for (;;) {
        CFIndex count = 0;
        CFDictionaryRef attrs = NULL;
        const UniChar *c = provide(at, &count, &attrs, refCon);
        if (!c || count <= 0) break;
        CFStringRef s = CFStringCreateWithCharacters(NULL, c, count);
        CFAttributedStringReplaceString(a, CFRangeMake(at, 0), s);
        CFAttributedStringSetAttributes(a, CFRangeMake(at, count), attrs, true);
        CFRelease(s);
        at += count;
        if (dispose) dispose(c, refCon);
    }
    CTLineRef l = CTLineCreateWithAttributedString(a);
    CFRelease(a);
    return l;
}

void CTRunGetBaseAdvancesAndOrigins(CTRunRef run, CFRange range, CGSize advances[], CGPoint origins[])
{
    if (!run || range.location < 0 || range.location >= run->count) return;
    CFIndex n = range.length ? range.length : run->count - range.location;
    if (range.location + n > run->count) n = run->count - range.location;
    for (CFIndex i = 0; i < n; i++) {
        if (advances) advances[i] = run->advances[range.location + i];
        if (origins) origins[i] = CGPointZero;
    }
}

/* ---- descriptors, collections, the manager ---- */
CFArrayRef CTFontDescriptorCreateMatchingFontDescriptorsWithOptions(CTFontDescriptorRef descriptor, CFSetRef mandatory, CFOptionFlags options)
{
    return CTFontDescriptorCreateMatchingFontDescriptors(descriptor, mandatory);
}

bool CTFontDescriptorMatchFontDescriptorsWithProgressHandler(CFArrayRef descriptors, CFSetRef mandatory, CTFontDescriptorProgressHandler handler)
{
    if (!descriptors || !handler) return false;
    CFArrayRef in = CFArrayCreateCopy(NULL, descriptors);
    CFSetRef need = mandatory ? CFRetain(mandatory) : NULL;
    CTFontDescriptorProgressHandler h = Block_copy(handler);
    dispatch_async(dispatch_get_global_queue(0, 0), ^{
        CFMutableArrayRef found = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        for (CFIndex i = 0; i < CFArrayGetCount(in); i++) {
            CFArrayRef a = CTFontDescriptorCreateMatchingFontDescriptors(CFArrayGetValueAtIndex(in, i), need);
            if (a) { CFArrayAppendArray(found, a, CFRangeMake(0, CFArrayGetCount(a))); CFRelease(a); }
        }
        CFMutableDictionaryRef info = dict();
        CFDictionarySetValue(info, kCTFontDescriptorMatchingSourceDescriptor, CFArrayGetCount(in) ? CFArrayGetValueAtIndex(in, 0) : kCFNull);
        if (h(kCTFontDescriptorMatchingDidBegin, info)) {
            CFDictionarySetValue(info, kCTFontDescriptorMatchingResult, found);
            h(kCTFontDescriptorMatchingDidFinish, info);
        }
        CFRelease(info);
        CFRelease(found);
        CFRelease(in);
        if (need) CFRelease(need);
        Block_release(h);
    });
    return true;
}

CTFontDescriptorRef CTFontDescriptorCreateForCSSFamily(CFStringRef css, CFStringRef language)
{
    static const struct { const char *css, *family; } m[] = { {"serif", "Times"}, {"sans-serif", "Helvetica"}, {"monospace", "Courier"},
        {"cursive", "Apple Chancery"}, {"fantasy", "Papyrus"} };
    char b[64];
    if (!css || !CFStringGetCString(css, b, sizeof b, kCFStringEncodingUTF8)) return NULL;
    const char *p = strrchr(b, ' ');
    for (unsigned i = 0; i < 5; i++) {
        if (strcasecmp(p ? p + 1 : b, m[i].css)) continue;
        CFStringRef name = cfstr(m[i].family);
        CTFontDescriptorRef r = ct_face_by_name(name) ? CTFontDescriptorCreateWithNameAndSize(name, 0) : NULL;
        CFRelease(name);
        return r;
    }
    return NULL;
}

CFArrayRef CTFontCollectionCopyFontAttribute(CTFontCollectionRef collection, CFStringRef attributeName, CTFontCollectionCopyOptions options)
{
    CFArrayRef a = CTFontCollectionCreateMatchingFontDescriptors(collection);
    CFMutableArrayRef r = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (CFIndex i = 0; a && i < CFArrayGetCount(a); i++) {
        CFTypeRef v = CTFontDescriptorCopyAttribute(CFArrayGetValueAtIndex(a, i), attributeName);
        int unique = options & kCTFontCollectionCopyUnique;
        if (!unique || !v || !CFArrayContainsValue(r, CFRangeMake(0, CFArrayGetCount(r)), v)) CFArrayAppendValue(r, v ? v : kCFNull);
        if (v) CFRelease(v);
    }
    if (a) CFRelease(a);
    if (options & kCTFontCollectionCopyStandardSort) CFArraySortValues(r, CFRangeMake(0, CFArrayGetCount(r)), (CFComparatorFunction)CFStringCompare, NULL);
    return r;
}

static void report(CFArrayRef urls, CTFontManagerScope scope, int add, bool (^handler)(CFArrayRef errors, bool done))
{
    CFMutableArrayRef errors = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (CFIndex i = 0; urls && i < CFArrayGetCount(urls); i++) {
        CFURLRef u = CFArrayGetValueAtIndex(urls, i);
        CFErrorRef e = NULL;
        bool ok = add ? CTFontManagerRegisterFontsForURL(u, scope, &e) : CTFontManagerUnregisterFontsForURL(u, scope, &e);
        if (!ok && e) { CFArrayAppendValue(errors, e); CFRelease(e); }
    }
    if (handler) handler(errors, true);
    CFRelease(errors);
}
void CTFontManagerRegisterFontURLs(CFArrayRef urls, CTFontManagerScope scope, bool enabled, bool (^handler)(CFArrayRef errors, bool done))
{
    report(urls, scope, 1, handler);
}
void CTFontManagerUnregisterFontURLs(CFArrayRef urls, CTFontManagerScope scope, bool (^handler)(CFArrayRef errors, bool done))
{
    report(urls, scope, 0, handler);
}
bool CTFontManagerIsSupportedFont(CFURLRef url)
{
    CFArrayRef a = CTFontManagerCreateFontDescriptorsFromURL(url);
    bool r = a && CFArrayGetCount(a);
    if (a) CFRelease(a);
    return r;
}
CFComparisonResult CTFontManagerCompareFontFamilyNames(const void *family1, const void *family2, void *context)
{
    return CFStringCompare(family1, family2, kCFCompareCaseInsensitive | kCFCompareLocalized | kCFCompareNumerically);
}
void CTFontManagerEnableSystemVisibleFonts(void) {}

/* from the horizontal origin to the vertical one: half the advance left, the ascent down */
void CTFontGetVerticalTranslationsForGlyphs(CTFontRef font, const CGGlyph glyphs[], CGSize translations[], CFIndex count)
{
    for (CFIndex i = 0; font && i < count; i++) translations[i] = CGSizeMake(-ct_font_advance(font, glyphs[i]) / 2, -font->ascent);
}

CGFloat CTFontGetDefaultAscent(CTFontRef f) { return CTFontGetAscent(f); }

/* the text a glyph stands for: the lowest character the cmap maps to it; "" when none does */
CFStringRef CTFontCopyStringForGlyph(CTFontRef f, CGGlyph g)
{
    CFStringRef out = NULL;
    if (f) {
        hb_set_t *all = hb_set_create();
        hb_face_collect_unicodes(hb_font_get_face(f->hb), all);
        hb_codepoint_t c = HB_SET_VALUE_INVALID, glyph;
        while (!out && hb_set_next(all, &c))
            if (hb_font_get_nominal_glyph(f->hb, c, &glyph) && glyph == g) {
                uint32_t u = CFSwapInt32HostToLittle(c);
                out = CFStringCreateWithBytes(NULL, (const UInt8 *)&u, 4, kCFStringEncodingUTF32LE, false);
            }
        hb_set_destroy(all);
    }
    return out ? out : CFSTR("");
}

/* a name of the font's name table in the first of the languages that has it, else in English; the PostScript name
 * answers no language */
CFStringRef CTFontCopyLocalizedNameByIDWithLanguages(CTFontRef f, uint16_t id, CFArrayRef languages, CFStringRef *actual)
{
    if (actual) *actual = NULL;
    if (!f) return NULL;
    hb_face_t *face = hb_font_get_face(f->hb);
    CFIndex n = languages ? CFArrayGetCount(languages) : 0;
    for (CFIndex i = 0; i <= n; i++) {
        char tag[64] = "en";
        if (i < n) CFStringGetCString(CFArrayGetValueAtIndex(languages, i), tag, sizeof tag, kCFStringEncodingUTF8);
        unsigned size = 0;
        hb_language_t lang = hb_language_from_string(tag, -1);
        unsigned len = hb_ot_name_get_utf8(face, id, lang, &size, NULL);
        if (!len) continue;
        char *b = malloc(len + 1);
        size = len + 1;
        hb_ot_name_get_utf8(face, id, lang, &size, b);
        CFStringRef s = CFStringCreateWithCString(NULL, b, kCFStringEncodingUTF8);
        free(b);
        if (actual && id != 6) *actual = CFStringCreateWithCString(NULL, tag, kCFStringEncodingUTF8);
        return s;
    }
    return NULL;
}

/* ---- glyph info made from a glyph: it has no name and no character collection ---- */
void ct_glyphinfo_fin(void *o) { CFRelease(((struct __CTGlyphInfo *)o)->string); }
CFTypeID CTGlyphInfoGetTypeID(void) { return ct_typeid(CT_GLYPHINFO); }
CTGlyphInfoRef CTGlyphInfoCreateWithGlyph(CGGlyph glyph, CTFontRef font, CFStringRef baseString)
{
    if (!font || !baseString || glyph >= CTFontGetGlyphCount(font)) return NULL;
    struct __CTGlyphInfo *g = ct_new(CT_GLYPHINFO, sizeof *g);
    g->glyph = glyph;
    g->string = CFStringCreateCopy(NULL, baseString);
    return (CTGlyphInfoRef)g;
}
CGGlyph CTGlyphInfoGetGlyph(CTGlyphInfoRef info) { return info ? ((const struct __CTGlyphInfo *)info)->glyph : 0; }
CFStringRef CTGlyphInfoGetGlyphName(CTGlyphInfoRef info) { (void)info; return NULL; }
CGFontIndex CTGlyphInfoGetCharacterIdentifier(CTGlyphInfoRef info) { (void)info; return 0; }
CTCharacterCollection CTGlyphInfoGetCharacterCollection(CTGlyphInfoRef info) { (void)info; return 0; }

CFStringRef CTFontDescriptorCopyName(CTFontDescriptorRef descriptor, CFStringRef key)
{
    if (!descriptor || !key) return NULL;
    CTFontDescriptorRef match = CTFontDescriptorCreateMatchingFontDescriptor(descriptor, NULL);
    if (!match) return NULL;
    CTFontRef f = CTFontCreateWithFontDescriptor(match, 0, NULL);
    CFStringRef r = f ? CTFontCopyName(f, key) : NULL;
    if (f) CFRelease(f);
    CFRelease(match);
    return r;
}

/* fonts installed for the user or the system answer "persistent"; any other file, registered or not, "none" */
CTFontManagerScope CTFontManagerGetScopeForURL(CFURLRef fontURL)
{
    char p[PATH_MAX];
    if (!fontURL || !CFURLGetFileSystemRepresentation(fontURL, true, (UInt8 *)p, sizeof p) || access(p, F_OK)) return kCTFontManagerScopeNone;
    const char *home = getenv("HOME");
    size_t n = home ? strlen(home) : 0;
    const char *q = n && !strncmp(p, home, n) ? p + n : p;
    if (!strncmp(q, "/System/Library/Fonts/", 22) || !strncmp(q, "/Library/Fonts/", 15) || !strncmp(p, "/usr/local/share/fonts/", 23))
        return kCTFontManagerScopePersistent;
    return kCTFontManagerScopeNone;
}

/* The name of the system font of a weight (UIFoundation builds its system fonts from it).  Measured on CoreText of
 * macOS 26.7.2: kind 0 takes the heaviest weight not above the one asked, the others the lightest not below it. */
CFStringRef CTFontDescriptorCopyNameForSystemFontOfWeight(int kind, CGFloat weight)
{
    static const double at[] = { -0.8, -0.6, -0.4, 0, 0.23, 0.3, 0.4, 0.56, 0.62 };
    static CFStringRef const name[] = {
        CFSTR(".AppleSystemUIFontUltraLight"), CFSTR(".AppleSystemUIFontThin"), CFSTR(".AppleSystemUIFontLight"),
        CFSTR(".AppleSystemUIFont"), CFSTR(".AppleSystemUIFontMedium"), CFSTR(".AppleSystemUIFontDemi"),
        CFSTR(".AppleSystemUIFontBold"), CFSTR(".AppleSystemUIFontHeavy"), CFSTR(".AppleSystemUIFontBlack"),
    };
    int i;
    if (kind) for (i = 0; i < 8 && at[i] < weight; i++) { }
    else for (i = 8; i > 0 && at[i] > weight; i--) { }
    return CFRetain(name[i]);
}
