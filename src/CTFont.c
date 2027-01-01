/* CTFont: metrics, names, glyphs and their outlines.  BSD-2-Clause. */
#include "ct_int.h"

static int16_t s16(const uint8_t *p) { return (int16_t)(p[0] << 8 | p[1]); }

static const uint8_t *table(hb_face_t *face, hb_tag_t tag, hb_blob_t **blob, unsigned *len)
{
    *blob = hb_face_reference_table(face, tag);
    return (const uint8_t *)hb_blob_get_data(*blob, len);
}

static void metrics(struct __CTFont *f)
{
    hb_blob_t *b;
    unsigned n;
    double u = f->size / f->upem;
    const uint8_t *t = table(f->face->face, HB_TAG('h', 'h', 'e', 'a'), &b, &n);
    if (n >= 10) { f->ascent = s16(t + 4) * u; f->descent = -s16(t + 6) * u; f->leading = s16(t + 8) * u; }
    hb_blob_destroy(b);
    t = table(f->face->face, HB_TAG('O', 'S', '/', '2'), &b, &n);
    if (n >= 90) { f->xheight = s16(t + 86) * u; f->cap = s16(t + 88) * u; }
    hb_blob_destroy(b);
    t = table(f->face->face, HB_TAG('p', 'o', 's', 't'), &b, &n);
    if (n >= 12) {
        f->slant = (int32_t)((uint32_t)t[4] << 24 | t[5] << 16 | t[6] << 8 | t[7]) / 65536.0;
        f->uline_pos = s16(t + 8) * u;
        f->uline_thick = s16(t + 10) * u;
    }
    hb_blob_destroy(b);
    t = table(f->face->face, HB_TAG('h', 'e', 'a', 'd'), &b, &n);
    if (n >= 44) f->bbox = CGRectMake(s16(t + 36) * u, s16(t + 38) * u, (s16(t + 40) - s16(t + 36)) * u, (s16(t + 42) - s16(t + 38)) * u);
    hb_blob_destroy(b);
    /* variable fonts move these through MVAR */
    if (hb_ot_var_has_data(f->face->face)) {
        hb_position_t v;
        if (hb_ot_metrics_get_position(f->hb, HB_OT_METRICS_TAG_X_HEIGHT, &v)) f->xheight = v * f->scale;
        if (hb_ot_metrics_get_position(f->hb, HB_OT_METRICS_TAG_CAP_HEIGHT, &v)) f->cap = v * f->scale;
        if (hb_ot_metrics_get_position(f->hb, HB_OT_METRICS_TAG_UNDERLINE_OFFSET, &v)) f->uline_pos = v * f->scale;
        if (hb_ot_metrics_get_position(f->hb, HB_OT_METRICS_TAG_UNDERLINE_SIZE, &v)) f->uline_thick = v * f->scale;
    }
    /* a font without OS/2 heights: measured from the glyphs */
    hb_codepoint_t g;
    hb_glyph_extents_t e;
    if (f->cap == 0 && hb_font_get_nominal_glyph(f->hb, 'H', &g) && hb_font_get_glyph_extents(f->hb, g, &e)) f->cap = e.y_bearing * f->scale;
    if (f->xheight == 0 && hb_font_get_nominal_glyph(f->hb, 'x', &g) && hb_font_get_glyph_extents(f->hb, g, &e)) f->xheight = e.y_bearing * f->scale;
}

static void set_variations(struct __CTFont *f)
{
    hb_variation_t v[32];
    unsigned n = 0;
    CFDictionaryRef d = f->attrs ? CFDictionaryGetValue(f->attrs, kCTFontVariationAttribute) : NULL;
    int have_opsz = 0;
    if (!hb_ot_var_has_data(f->face->face)) return;
    if (d) {
        CFIndex c = CFDictionaryGetCount(d);
        const void **k = malloc(sizeof(void *) * c * 2), **vals = k + c;
        CFDictionaryGetKeysAndValues(d, k, vals);
        for (CFIndex i = 0; i < c && n < 31; i++) {
            long long tag;
            double value;
            if (CFNumberGetValue(k[i], kCFNumberLongLongType, &tag) && CFNumberGetValue(vals[i], kCFNumberDoubleType, &value)) {
                v[n].tag = (hb_tag_t)tag;
                v[n].value = value;
                if (tag == HB_TAG('o', 'p', 's', 'z')) have_opsz = 1;
                n++;
            }
        }
        free(k);
    }
    if (f->face->instance >= 0) hb_font_set_var_named_instance(f->hb, f->face->instance);
    hb_ot_var_axis_info_t a;
    if (!have_opsz && hb_ot_var_find_axis_info(f->face->face, HB_TAG('o', 'p', 's', 'z'), &a)) {
        hb_font_set_variation(f->hb, HB_TAG('o', 'p', 's', 'z'), f->size);
    }
    for (unsigned i = 0; i < n; i++) hb_font_set_variation(f->hb, v[i].tag, v[i].value);
}

CTFontRef ct_font_new(ct_face *face, CGFloat size, const CGAffineTransform *m, CFDictionaryRef attrs)
{
    if (!face) return NULL;
    if (size == 0) {
        CFNumberRef s = attrs ? CFDictionaryGetValue(attrs, kCTFontSizeAttribute) : NULL;
        double v = 0;
        if (s) CFNumberGetValue(s, kCFNumberDoubleType, &v);
        size = v != 0 ? v : 12;
    }
    struct __CTFont *f = ct_new(CT_FONT, sizeof *f);
    f->face = face;
    f->size = size;
    f->matrix = m ? *m : CGAffineTransformIdentity;
    f->attrs = attrs ? CFRetain(attrs) : NULL;
    f->ui_type = -1;
    f->upem = hb_face_get_upem(face->face);
    f->scale = size / f->upem / CT_UNIT;
    f->hb = hb_font_create(face->face);
    hb_font_set_scale(f->hb, f->upem * CT_UNIT, f->upem * CT_UNIT);
    set_variations(f);
    f->hb = ct_variation_font(f->hb);
    metrics(f);
    ct_text_style_metrics(f);
    CGPoint o;
    CGFloat k = ct_font_image_scale(f, &o);      /* the emoji font's line grows with its pictures */
    f->ascent *= k;
    f->descent *= k;
    return f;
}
void ct_font_fin(void *o)
{
    struct __CTFont *f = o;
    hb_font_destroy(f->hb);
    if (f->attrs) CFRelease(f->attrs);
    if (f->client) CFRelease(f->client);
}
Boolean ct_font_equal(CFTypeRef a, CFTypeRef b)
{
    const struct __CTFont *x = a, *y = b;
    return x->face == y->face && x->size == y->size && CGAffineTransformEqualToTransform(x->matrix, y->matrix)
        && (x->attrs == y->attrs || (x->attrs && y->attrs && CFEqual(x->attrs, y->attrs)));
}
CFHashCode ct_font_hash(CFTypeRef a) { const struct __CTFont *f = a; return (CFHashCode)((uintptr_t)f->face >> 4) ^ (CFHashCode)(f->size * 64); }
/* One object a client hangs on a font: UIFoundation keeps what it knows about an NSFont there (CoreText of macOS
 * 26.7.2 keeps and releases it). */
CFTypeRef CTFontGetClientObject(CTFontRef font) { return font ? ((const struct __CTFont *)font)->client : NULL; }
void CTFontSetClientObject(CTFontRef font, CFTypeRef object)
{
    struct __CTFont *f = (struct __CTFont *)font;
    if (!f || f->client == object) return;
    CFTypeRef old = f->client;
    f->client = object ? CFRetain(object) : NULL;
    if (old) CFRelease(old);
}
CFTypeID CTFontGetTypeID(void) { return ct_typeid(CT_FONT); }

/* Apple's answer to a name it does not know */
static ct_face *last_resort(void)
{
    static const char *const names[] = { "Helvetica", "BucharestUI-Regular", "Inter-Regular", "DejaVuSans" };
    for (unsigned i = 0; i < 4; i++) {
        CFStringRef n = CFStringCreateWithCString(NULL, names[i], kCFStringEncodingUTF8);
        ct_face *f = ct_face_by_name(n);
        CFRelease(n);
        if (f) return f;
    }
    CFArrayRef a = ct_faces_all();
    return CFArrayGetCount(a) ? (ct_face *)CFArrayGetValueAtIndex(a, 0) : NULL;
}

CTFontRef ct_font_default(void) { return ct_font_new(last_resort(), 12, NULL, NULL); }

CTFontRef CTFontCreateWithNameAndOptions(CFStringRef name, CGFloat size, const CGAffineTransform *matrix, CTFontOptions options)
{
    ct_face *f = ct_face_by_name(name);
    return ct_font_new(f ? f : last_resort(), size, matrix, NULL);
}
CTFontRef CTFontCreateWithName(CFStringRef name, CGFloat size, const CGAffineTransform *matrix) { return CTFontCreateWithNameAndOptions(name, size, matrix, 0); }

CTFontRef CTFontCreateWithFontDescriptorAndOptions(CTFontDescriptorRef descriptor, CGFloat size, const CGAffineTransform *matrix, CTFontOptions options)
{
    ct_face *f = ct_desc_resolve(descriptor);
    if (!f) f = last_resort();
    return ct_font_new(f, size, matrix, descriptor ? descriptor->attrs : NULL);
}
CTFontRef CTFontCreateWithFontDescriptor(CTFontDescriptorRef descriptor, CGFloat size, const CGAffineTransform *matrix)
{
    return CTFontCreateWithFontDescriptorAndOptions(descriptor, size, matrix, 0);
}

/* The system's UI fonts by type (CTFontUIFontType 0..27): name, size, and the line gap Apple gives some of them.
 * Recorded with CoreText/fonts/probe/fontprobe.c on macOS 26.7.2. */
CTFontRef CTFontCreateUIFontForLanguage(CTFontUIFontType uiType, CGFloat size, CFStringRef language)
{
    static const struct { const char *name; float size; } ui[28] = {
        {"Helvetica", 12}, {"Menlo-Regular", 10}, {".SFNS-Regular", 13}, {".SFNS-Bold", 13}, {".SFNS-Regular", 11}, {".SFNS-Bold", 11},
        {".SFNS-Regular", 9}, {".SFNS-Bold", 9}, {".SFNS-Regular", 12}, {".SFNS-Regular", 13}, {".SFNS-Regular", 10}, {".SFNS-Regular", 13},
        {".SFNS-Regular", 13}, {".SFNS-Regular", 13}, {".Keyboard", 13}, {".SFNS-Bold", 13}, {".SFNS-Regular", 13}, {".SFNS-Regular", 11},
        {".SFNS-Bold", 13}, {".SFNS-Regular", 9}, {".SFNS-Bold", 9}, {".SFNS-Regular", 11}, {".SFNS-Regular", 10}, {".SFNS-Regular", 13},
        {".SFNS-Regular", 11}, {".SFNS-Regular", 11}, {".SFNS-Regular", 12}, {".SFNS-RegularItalic", 13},
    };
    if ((int)uiType < 0 || (int)uiType > 27) return NULL;
    CFStringRef n = CFStringCreateWithCString(NULL, ui[uiType].name, kCFStringEncodingUTF8);
    ct_face *f = ct_face_by_name(n);
    CFRelease(n);
    struct __CTFont *r = (struct __CTFont *)ct_font_new(f ? f : last_resort(), size != 0 ? size : ui[uiType].size, NULL, NULL);
    if (r) r->ui_type = uiType;
    /* the one type with a line gap of its own: 108.6 units of 2048 */
    if (r && uiType == 15) r->leading = r->size * 108.6 / 2048;
    return r;
}

CTFontRef CTFontCreateCopyWithAttributes(CTFontRef font, CGFloat size, const CGAffineTransform *matrix, CTFontDescriptorRef attributes)
{
    if (!font) return NULL;
    ct_face *face = font->face;
    CFDictionaryRef merged = font->attrs ? CFRetain(font->attrs) : NULL;
    if (attributes) {
        CFMutableDictionaryRef d = merged ? CFDictionaryCreateMutableCopy(NULL, 0, merged) : CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFIndex c = CFDictionaryGetCount(attributes->attrs);
        const void **k = malloc(sizeof(void *) * c * 2 + 1), **v = k + c;
        CFDictionaryGetKeysAndValues(attributes->attrs, k, v);
        for (CFIndex i = 0; i < c; i++) CFDictionarySetValue(d, k[i], v[i]);
        free(k);
        if (merged) CFRelease(merged);
        merged = d;
        if (CFDictionaryContainsKey(attributes->attrs, kCTFontNameAttribute) || CFDictionaryContainsKey(attributes->attrs, kCTFontFamilyNameAttribute) || attributes->face) {
            ct_face *o = ct_desc_resolve(attributes);
            if (o) face = o;
        }
    }
    CTFontRef r = ct_font_new(face, size != 0 ? size : font->size, matrix ? matrix : &font->matrix, merged);
    if (merged) CFRelease(merged);
    return r;
}

CTFontRef CTFontCreateCopyWithSymbolicTraits(CTFontRef font, CGFloat size, const CGAffineTransform *matrix, CTFontSymbolicTraits value, CTFontSymbolicTraits mask)
{
    if (!font) return NULL;
    CTFontDescriptorRef d = ct_desc_new(font->attrs, font->face);
    CTFontDescriptorRef n = CTFontDescriptorCreateCopyWithSymbolicTraits(d, value, mask);
    CFRelease(d);
    if (!n) return NULL;
    CTFontRef r = ct_font_new(n->face, size != 0 ? size : font->size, matrix ? matrix : &font->matrix, n->attrs);
    CFRelease(n);
    return r;
}

CTFontRef CTFontCreateCopyWithFamily(CTFontRef font, CGFloat size, const CGAffineTransform *matrix, CFStringRef family)
{
    if (!font || !family) return NULL;
    ct_face *f = ct_face_by_family(family, font->face->weight, font->face->italic);
    return f ? ct_font_new(f, size != 0 ? size : font->size, matrix ? matrix : &font->matrix, NULL) : NULL;
}

CTFontDescriptorRef CTFontCopyFontDescriptor(CTFontRef font)
{
    if (!font) return NULL;
    CFMutableDictionaryRef d = font->attrs ? CFDictionaryCreateMutableCopy(NULL, 0, font->attrs) : CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef s = CFNumberCreate(NULL, kCFNumberCGFloatType, &font->size);
    CFDictionarySetValue(d, kCTFontNameAttribute, font->face->ps);
    CFDictionarySetValue(d, kCTFontSizeAttribute, s);
    CFRelease(s);
    CTFontDescriptorRef r = ct_desc_new(d, font->face);
    CFRelease(d);
    return r;
}

CFTypeRef CTFontCopyAttribute(CTFontRef font, CFStringRef attribute)
{
    if (!font || !attribute) return NULL;
    if (CFEqual(attribute, kCTFontSizeAttribute)) return CFNumberCreate(NULL, kCFNumberCGFloatType, &font->size);
    CTFontDescriptorRef d = CTFontCopyFontDescriptor(font);
    CFTypeRef r = CTFontDescriptorCopyAttribute(d, attribute);
    CFRelease(d);
    return r;
}

CGFloat CTFontGetSize(CTFontRef f) { return f ? f->size : 0; }
CGAffineTransform CTFontGetMatrix(CTFontRef f) { return f ? f->matrix : CGAffineTransformIdentity; }
CTFontSymbolicTraits CTFontGetSymbolicTraits(CTFontRef f)
{
    CFDictionaryRef t = f ? CTFontCopyTraits(f) : NULL;
    long long v = 0;
    if (t) { CFNumberGetValue(CFDictionaryGetValue(t, kCTFontSymbolicTrait), kCFNumberLongLongType, &v); CFRelease(t); }
    return (CTFontSymbolicTraits)v;
}
CFDictionaryRef CTFontCopyTraits(CTFontRef f) { return f ? (CFDictionaryRef)CTFontCopyAttribute(f, kCTFontTraitsAttribute) : NULL; }
CGFloat CTFontGetAscent(CTFontRef f) { return f ? f->ascent : 0; }
CGFloat CTFontGetDescent(CTFontRef f) { return f ? f->descent : 0; }
CGFloat CTFontGetLeading(CTFontRef f) { return f ? f->leading : 0; }
unsigned CTFontGetUnitsPerEm(CTFontRef f) { return f ? f->upem : 0; }
CFIndex CTFontGetGlyphCount(CTFontRef f) { return f ? hb_face_get_glyph_count(f->face->face) : 0; }
CGRect CTFontGetBoundingBox(CTFontRef f) { return f ? f->bbox : CGRectNull; }
CGFloat CTFontGetUnderlinePosition(CTFontRef f) { return f ? f->uline_pos : 0; }
CGFloat CTFontGetUnderlineThickness(CTFontRef f) { return f ? f->uline_thick : 0; }
CGFloat CTFontGetSlantAngle(CTFontRef f) { return f ? f->slant : 0; }
CGFloat CTFontGetCapHeight(CTFontRef f) { return f ? f->cap : 0; }
CGFloat CTFontGetXHeight(CTFontRef f) { return f ? f->xheight : 0; }

CFStringRef CTFontCopyPostScriptName(CTFontRef f) { return f ? CFRetain(f->face->ps) : NULL; }
CFStringRef CTFontCopyFamilyName(CTFontRef f) { return f ? CFRetain(f->face->family) : NULL; }
CFStringRef CTFontCopyFullName(CTFontRef f) { return f ? CFRetain(f->face->full) : NULL; }
CFStringRef CTFontCopyDisplayName(CTFontRef f) { return f ? CFRetain(f->face->full) : NULL; }
CFStringRef CTFontCopyName(CTFontRef f, CFStringRef key)
{
    if (!f || !key) return NULL;
    if (CFEqual(key, kCTFontFamilyNameKey)) return CFRetain(f->face->family);
    if (CFEqual(key, kCTFontSubFamilyNameKey) || CFEqual(key, kCTFontStyleNameKey)) return CFRetain(f->face->style);
    if (CFEqual(key, kCTFontFullNameKey)) return CFRetain(f->face->full);
    if (CFEqual(key, kCTFontPostScriptNameKey)) return CFRetain(f->face->ps);
    const struct { CFStringRef k; unsigned id; } t[] = {
        { kCTFontCopyrightNameKey, 0 }, { kCTFontUniqueNameKey, 3 }, { kCTFontVersionNameKey, 5 }, { kCTFontTrademarkNameKey, 7 },
        { kCTFontManufacturerNameKey, 8 }, { kCTFontDesignerNameKey, 9 }, { kCTFontDescriptionNameKey, 10 }, { kCTFontVendorURLNameKey, 11 },
        { kCTFontDesignerURLNameKey, 12 }, { kCTFontLicenseNameKey, 13 }, { kCTFontLicenseURLNameKey, 14 }, { kCTFontSampleTextNameKey, 19 },
        { kCTFontPostScriptCIDNameKey, 20 },
    };
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) if (CFEqual(key, t[i].k)) return ct_face_name(f->face, t[i].id);
    return NULL;
}
CFStringRef CTFontCopyLocalizedName(CTFontRef f, CFStringRef key, CFStringRef *actualLanguage)
{
    CFStringRef r = CTFontCopyName(f, key);
    if (actualLanguage) *actualLanguage = r ? CFSTR("en") : NULL;
    return r;
}

CFCharacterSetRef CTFontCopyCharacterSet(CTFontRef f)
{
    if (!f) return NULL;
    CFMutableCharacterSetRef cs = CFCharacterSetCreateMutable(NULL);
    hb_set_t *s = hb_set_create();
    hb_face_collect_unicodes(f->face->face, s);
    hb_codepoint_t first = HB_SET_VALUE_INVALID, last = HB_SET_VALUE_INVALID;
    while (hb_set_next_range(s, &first, &last))
        CFCharacterSetAddCharactersInRange(cs, CFRangeMake(first, last - first + 1));
    hb_set_destroy(s);
    return cs;
}

CFArrayRef CTFontCopyAvailableTables(CTFontRef f, CTFontTableOptions options)
{
    if (!f) return NULL;
    hb_tag_t tags[128];
    unsigned n = 128;
    hb_face_get_table_tags(f->face->face, 0, &n, tags);
    CFMutableArrayRef a = CFArrayCreateMutable(NULL, n, NULL);
    for (unsigned i = 0; i < n; i++) CFArrayAppendValue(a, (const void *)(uintptr_t)tags[i]);
    return a;
}
CFDataRef CTFontCopyTable(CTFontRef f, CTFontTableTag table_tag, CTFontTableOptions options)
{
    if (!f) return NULL;
    hb_blob_t *b;
    unsigned n;
    const uint8_t *t = table(f->face->face, table_tag, &b, &n);
    CFDataRef r = n ? CFDataCreate(NULL, t, n) : NULL;
    hb_blob_destroy(b);
    return r;
}

/* ---- glyphs ---- */
bool CTFontGetGlyphsForCharacters(CTFontRef f, const UniChar *characters, CGGlyph *glyphs, CFIndex count)
{
    if (!f) return false;
    bool all = true;
    for (CFIndex i = 0; i < count; i++) {
        hb_codepoint_t c = characters[i], g = 0;
        int pair = (c & 0xfc00) == 0xd800 && i + 1 < count && (characters[i + 1] & 0xfc00) == 0xdc00;
        if (pair) c = 0x10000 + ((c & 0x3ff) << 10) + (characters[i + 1] & 0x3ff);
        if (!hb_font_get_nominal_glyph(f->hb, c, &g)) { g = 0; all = false; }
        glyphs[i] = (CGGlyph)g;
        if (pair) glyphs[++i] = 0;
    }
    return all;
}

CGGlyph CTFontGetGlyphWithName(CTFontRef f, CFStringRef glyphName)
{
    char s[128];
    hb_codepoint_t g = 0;
    if (!f || !glyphName || !CFStringGetCString(glyphName, s, sizeof s, kCFStringEncodingUTF8) || !hb_font_get_glyph_from_name(f->hb, s, -1, &g)) return 0;
    return (CGGlyph)g;
}
CFStringRef CTFontCopyNameForGlyph(CTFontRef f, CGGlyph glyph)
{
    char s[128];
    if (!f || !hb_font_get_glyph_name(f->hb, glyph, s, sizeof s)) return NULL;
    return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8);
}

int ct_font_advance_units(CTFontRef, CGGlyph, int);
double ct_font_advance(CTFontRef f, CGGlyph g) { return ct_font_advance_units(f, g, hb_font_get_glyph_h_advance(f->hb, g)) * f->scale; }

double CTFontGetAdvancesForGlyphs(CTFontRef f, CTFontOrientation orientation, const CGGlyph *glyphs, CGSize *advances, CFIndex count)
{
    if (!f) return 0;
    double sum = 0;
    for (CFIndex i = 0; i < count; i++) {
        double a = orientation == kCTFontOrientationVertical ? -hb_font_get_glyph_v_advance(f->hb, glyphs[i]) * f->scale : ct_font_advance(f, glyphs[i]);
        if (advances) advances[i] = CGSizeMake(a * f->matrix.a, a * f->matrix.b);
        sum += a * f->matrix.a;
    }
    return sum;
}

/* ---- outlines ---- */
typedef struct { CGMutablePathRef p; CGAffineTransform m; float sx, sy, lx, ly; int held; } pen;
/* a line back to the subpath's start is held back: closing draws it, and Apple's paths do not repeat it */
static void flush_line(pen *s) { if (s->held) { CGPathAddLineToPoint(s->p, &s->m, s->lx, s->ly); s->held = 0; } }
static void mv(hb_draw_funcs_t *d, void *data, hb_draw_state_t *st, float x, float y, void *u)
{ pen *s = data; flush_line(s); s->sx = x; s->sy = y; CGPathMoveToPoint(s->p, &s->m, x, y); }
static void ln(hb_draw_funcs_t *d, void *data, hb_draw_state_t *st, float x, float y, void *u)
{ pen *s = data; flush_line(s); if (x == s->sx && y == s->sy) { s->held = 1; s->lx = x; s->ly = y; } else CGPathAddLineToPoint(s->p, &s->m, x, y); }
static void qd(hb_draw_funcs_t *d, void *data, hb_draw_state_t *st, float cx, float cy, float x, float y, void *u)
{ pen *s = data; flush_line(s); CGPathAddQuadCurveToPoint(s->p, &s->m, cx, cy, x, y); }
static void cb(hb_draw_funcs_t *d, void *data, hb_draw_state_t *st, float ax, float ay, float bx, float by, float x, float y, void *u)
{ pen *s = data; flush_line(s); CGPathAddCurveToPoint(s->p, &s->m, ax, ay, bx, by, x, y); }
static void cl(hb_draw_funcs_t *d, void *data, hb_draw_state_t *st, void *u) { pen *s = data; s->held = 0; CGPathCloseSubpath(s->p); }

static hb_draw_funcs_t *funcs;
static pthread_once_t funcs_once = PTHREAD_ONCE_INIT;
static void make_funcs(void)
{
    funcs = hb_draw_funcs_create();
    hb_draw_funcs_set_move_to_func(funcs, mv, NULL, NULL);
    hb_draw_funcs_set_line_to_func(funcs, ln, NULL, NULL);
    hb_draw_funcs_set_quadratic_to_func(funcs, qd, NULL, NULL);
    hb_draw_funcs_set_cubic_to_func(funcs, cb, NULL, NULL);
    hb_draw_funcs_set_close_path_func(funcs, cl, NULL, NULL);
}

/* whether the glyph is made of other glyphs (a negative contour count in glyf) */
static int composite(hb_face_t *face, CGGlyph glyph)
{
    hb_blob_t *head = hb_face_reference_table(face, HB_TAG('h', 'e', 'a', 'd'));
    hb_blob_t *loca = hb_face_reference_table(face, HB_TAG('l', 'o', 'c', 'a'));
    hb_blob_t *glyf = hb_face_reference_table(face, HB_TAG('g', 'l', 'y', 'f'));
    unsigned nh, nl, ng;
    const uint8_t *h = (const uint8_t *)hb_blob_get_data(head, &nh), *l = (const uint8_t *)hb_blob_get_data(loca, &nl),
                  *g = (const uint8_t *)hb_blob_get_data(glyf, &ng);
    int is = 0;
    if (nh >= 52) {
        int wide = h[51] != 0;
        unsigned at = (unsigned)glyph * (wide ? 4 : 2), step = wide ? 4 : 2;
        if (at + 2 * step <= nl) {
            uint32_t from = 0, to = 0;
            for (unsigned k = 0; k < step; k++) { from = from << 8 | l[at + k]; to = to << 8 | l[at + step + k]; }
            if (!wide) { from *= 2; to *= 2; }
            if (to > from && from + 10 <= ng) is = (g[from] & 0x80) != 0;
        }
    }
    hb_blob_destroy(head);
    hb_blob_destroy(loca);
    hb_blob_destroy(glyf);
    return is;
}

/* A font away from its default: macOS takes the varied points unrounded, HarfBuzz's glyph extents round them first;
 * so the box comes from the outline's points.  Measured: a simple glyph's box is widened to whole font units, a
 * composite's is rounded to the nearest. */
static int varied_box(CTFontRef f, CGGlyph glyph, CGRect *r)
{
    unsigned n = 0, moved = 0;
    const int *c = hb_font_get_var_coords_normalized(f->hb, &n);
    for (unsigned i = 0; i < n; i++) moved |= c[i] != 0;
    if (!moved || f->face->color) return 0;
    pthread_once(&funcs_once, make_funcs);
    pen s = { .p = CGPathCreateMutable(), .m = CGAffineTransformMakeScale(1.0 / CT_UNIT, 1.0 / CT_UNIT) };
    hb_font_draw_glyph(f->hb, glyph, funcs, &s);
    int any = !CGPathIsEmpty(s.p);
    if (any) {
        /* the box of the control points, in whole font units */
        CGRect u = CGPathGetBoundingBox(s.p);
        double k = f->scale * CT_UNIT, x0 = CGRectGetMinX(u), y0 = CGRectGetMinY(u), x1 = CGRectGetMaxX(u), y1 = CGRectGetMaxY(u);
        if (composite(hb_font_get_face(f->hb), glyph)) { x0 = round(x0); y0 = round(y0); x1 = round(x1); y1 = round(y1); }
        else { x0 = floor(x0); y0 = floor(y0); x1 = ceil(x1); y1 = ceil(y1); }
        *r = CGRectMake(x0 * k, y0 * k, (x1 - x0) * k, (y1 - y0) * k);
    }
    CGPathRelease(s.p);
    return any;
}

CGRect CTFontGetBoundingRectsForGlyphs(CTFontRef f, CTFontOrientation orientation, const CGGlyph *glyphs, CGRect *boundingRects, CFIndex count)
{
    if (!f) return CGRectNull;
    CGRect all = CGRectNull;
    for (CFIndex i = 0; i < count; i++) {
        hb_glyph_extents_t e;
        CGRect r = CGRectZero;
        if (!varied_box(f, glyphs[i], &r) && hb_font_get_glyph_extents(f->hb, glyphs[i], &e))
            r = CGRectMake(e.x_bearing * f->scale, (e.y_bearing + e.height) * f->scale, e.width * f->scale, -e.height * f->scale);
        if (r.size.width != 0 && f->face->color) {
            CGPoint o;
            CGFloat k = ct_font_image_scale(f, &o);
            r = CGRectMake(o.x + r.origin.x * k, o.y + r.origin.y * k, r.size.width * k, r.size.height * k);
        }
        if (!CGAffineTransformIsIdentity(f->matrix) && r.size.width != 0) r = CGRectApplyAffineTransform(r, f->matrix);
        if (boundingRects) boundingRects[i] = r;
        if (r.size.width > 0 && r.size.height > 0) all = CGRectUnion(all, r);
    }
    return CGRectIsNull(all) ? CGRectZero : all;
}

CGRect CTFontGetOpticalBoundsForGlyphs(CTFontRef f, const CGGlyph *glyphs, CGRect *boundingRects, CFIndex count, CFOptionFlags options)
{
    if (!f) return CGRectNull;
    CGRect all = CGRectNull;
    for (CFIndex i = 0; i < count; i++) {
        CGRect r = CGRectMake(0, -f->descent, ct_font_advance(f, glyphs[i]), f->ascent + f->descent);
        if (boundingRects) boundingRects[i] = r;
        all = i ? CGRectUnion(all, r) : r;
    }
    return all;
}

/* Apple's emoji are not drawn at the font's size: below 24 points the pictures are larger than the em, set a little
 * to the right and below the baseline, and the advance is a whole number of points (measured on macOS 26.7.2 at the
 * sizes 1..30).  Returns 0 for any other font. */
static int emoji_metrics(CGFloat size, double *image, double *advance, double *x, double *y)
{
    static const double adv[] = { 0, 1, 3, 4, 5, 6, 8, 9, 11, 12, 13, 15, 16, 17, 19, 20, 21, 22, 22, 23, 23, 23, 24, 24, 25, 26, 26 };
    static const double left[] = { 0, .003, .013, .028, .050, .078, .113, .153, .200, .259, .288, .316, .345, .374, .402, .431, .460,
                                   .441, .420, .409, .385, .360, .345, .294, .252, .213, .156, .108, .056, 0 };
    *image = size <= 16 ? 1.25 * size : size <= 24 ? size / 2 + 12 : size;
    *y = size <= 16 ? -size / 4 : size <= 24 ? size / 8 - 6 : -size / 8;
    int i = size < 29 ? (int)size : 29;
    double t = size < 29 ? size - i : 0;
    *x = size < 29 ? left[i] + (left[i + 1] - left[i]) * t : 0;
    *advance = size >= 26 ? size : floor(adv[(int)size] + (adv[(int)size + 1] - adv[(int)size]) * (size - (int)size) + 0.01);
    return 1;
}
static int is_emoji(const struct __CTFont *f) { return f->face->color && CFStringHasSuffix(f->face->ps, CFSTR("AppleColorEmoji")); }
CGFloat ct_font_image_scale(CTFontRef f, CGPoint *origin)
{
    double image, advance, x, y;
    *origin = CGPointZero;
    if (!is_emoji(f) || !emoji_metrics(f->size, &image, &advance, &x, &y)) return 1;
    *origin = CGPointMake(x, y);
    return image / f->size;
}
/* the advance in units of the hb font: the emoji font's own for every other font */
int ct_font_advance_units(CTFontRef f, CGGlyph g, int units)
{
    double image, advance, x, y;
    if (!is_emoji(f) || units != (int)(f->upem * CT_UNIT) || !emoji_metrics(f->size, &image, &advance, &x, &y)) return units;
    return (int)lrint(advance / f->scale);
}
CGPathRef CTFontCreatePathForGlyph(CTFontRef f, CGGlyph glyph, const CGAffineTransform *matrix)
{
    if (!f) return NULL;
    pthread_once(&funcs_once, make_funcs);
    CGAffineTransform m = CGAffineTransformConcat(CGAffineTransformMakeScale(f->scale, f->scale), f->matrix);
    if (matrix) m = CGAffineTransformConcat(m, *matrix);
    pen s = { .p = CGPathCreateMutable(), .m = m };
    hb_font_draw_glyph(f->hb, glyph, funcs, &s);
    if (CGPathIsEmpty(s.p)) { CGPathRelease(s.p); return NULL; }
    return s.p;
}

/* positions are in text space: the context's text matrix places them, as CGContextShowGlyphsAtPositions does */
/* Glyphs are rasterised by CoreGraphics itself where it can: the same smoothing and weight as any Mac text, which
 * filled outlines do not have.  The CGFont is made once per face; a face in a collection is rebuilt as a font of
 * its own, since CoreGraphics takes no face index. */
static CGFontRef face_graphics_font(ct_face *face)
{
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    static struct { ct_face *face; CGFontRef font; } *made;
    static unsigned count, room;
    pthread_mutex_lock(&lock);
    for (unsigned i = 0; i < count; i++)
        if (made[i].face == face) { CGFontRef r = made[i].font; pthread_mutex_unlock(&lock); return r; }
    hb_blob_t *b = hb_face_reference_blob(face->face);
    unsigned n;
    const char *bytes = hb_blob_get_data(b, &n);
    if (n < 4 || !memcmp(bytes, "ttcf", 4)) {
        hb_face_t *one = hb_face_builder_create();
        hb_tag_t tags[128];
        unsigned total = 128;
        hb_face_get_table_tags(face->face, 0, &total, tags);
        for (unsigned i = 0; i < total && i < 128; i++) {
            hb_blob_t *t = hb_face_reference_table(face->face, tags[i]);
            hb_face_builder_add_table(one, tags[i], t);
            hb_blob_destroy(t);
        }
        hb_blob_destroy(b);
        b = hb_face_reference_blob(one);
        hb_face_destroy(one);
        bytes = hb_blob_get_data(b, &n);
    }
    CGFontRef r = NULL;
    if (n) {
        CFDataRef d = CFDataCreate(NULL, (const UInt8 *)bytes, n);
        CGDataProviderRef pr = CGDataProviderCreateWithCFData(d);
        r = CGFontCreateWithDataProvider(pr);
        CGDataProviderRelease(pr);
        CFRelease(d);
    }
    hb_blob_destroy(b);
    if (count == room) made = realloc(made, sizeof *made * (room = room ? room * 2 : 16));
    made[count].face = face;
    made[count++].font = r;
    pthread_mutex_unlock(&lock);
    return r;
}

/* the CGFont at the font's variation, retained */
static CGFontRef drawing_font(CTFontRef f)
{
    CGFontRef base = face_graphics_font(f->face);
    if (!base) return NULL;
    CFArrayRef axes = hb_ot_var_has_data(f->face->face) ? CGFontCopyVariationAxes(base) : NULL;
    if (!axes) return CGFontRetain(base);
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    unsigned n;
    const float *v = hb_font_get_var_coords_design(f->hb, &n);
    for (CFIndex i = 0; i < CFArrayGetCount(axes) && i < n; i++) {
        CFStringRef name = CFDictionaryGetValue(CFArrayGetValueAtIndex(axes, i), kCGFontVariationAxisName);
        double x = v[i];
        CFNumberRef num = CFNumberCreate(NULL, kCFNumberDoubleType, &x);
        if (name) CFDictionarySetValue(d, name, num);
        CFRelease(num);
    }
    CGFontRef r = CGFontCreateCopyWithVariations(base, d);
    CFRelease(d);
    CFRelease(axes);
    return r ? r : CGFontRetain(base);
}

static int draw_with_graphics(CTFontRef f, const CGGlyph *glyphs, const CGPoint *positions, size_t count, CGContextRef ctx)
{
    if (f->face->color || !count) return 0;
    CGFontRef cg = drawing_font(f);
    if (!cg) return 0;
    CGPoint *p = malloc(count * sizeof *p);
    CGAffineTransform back = CGAffineTransformInvert(f->matrix), text = CGContextGetTextMatrix(ctx);
    for (size_t i = 0; i < count; i++) p[i] = CGPointApplyAffineTransform(positions[i], back);
    CGContextSaveGState(ctx);
    CGContextConcatCTM(ctx, text);
    CGContextSetTextMatrix(ctx, f->matrix);
    CGContextSetFont(ctx, cg);
    CGContextSetFontSize(ctx, f->size);
    CGContextShowGlyphsAtPositions(ctx, glyphs, p, count);
    CGContextRestoreGState(ctx);
    CGContextSetTextMatrix(ctx, text);
    CGFontRelease(cg);
    free(p);
    return 1;
}

void ct_font_draw(CTFontRef f, const CGGlyph *glyphs, const CGPoint *positions, size_t count, CGContextRef ctx)
{
    if (f && ctx && draw_with_graphics(f, glyphs, positions, count, ctx)) return;
    if (!f || !ctx) return;
    CGContextSaveGState(ctx);
    CGContextConcatCTM(ctx, CGContextGetTextMatrix(ctx));
    CGContextBeginPath(ctx);
    for (size_t i = 0; i < count; i++) {
        if (f->face->color) {
            /* colour glyphs are painted one by one, between the outlines */
            CGContextFillPath(ctx);
            CGPoint o = CGPointZero;
            CGFloat k = ct_font_image_scale(f, &o);
            if (ct_font_draw_color(f, glyphs[i], CGPointMake(positions[i].x + o.x, positions[i].y + o.y), k, ctx)) continue;
        }
        CGAffineTransform t = CGAffineTransformMakeTranslation(positions[i].x, positions[i].y);
        CGPathRef p = CTFontCreatePathForGlyph(f, glyphs[i], &t);
        if (p) { CGContextAddPath(ctx, p); CGPathRelease(p); }
    }
    CGContextFillPath(ctx);
    CGContextRestoreGState(ctx);
}
void CTFontDrawGlyphs(CTFontRef font, const CGGlyph glyphs[], const CGPoint positions[], size_t count, CGContextRef context)
{
    ct_font_draw(font, glyphs, positions, count, context);
}
void CTFontDrawGlyphsWithAdvances(CTFontRef font, const CGGlyph *glyphs, const CGSize *advances, size_t count, CGContextRef context)
{
    CGPoint *p = malloc(sizeof *p * (count ? count : 1)), at = CGPointZero;
    for (size_t i = 0; i < count; i++) { p[i] = at; at.x += advances[i].width; at.y += advances[i].height; }
    ct_font_draw(font, glyphs, p, count, context);
    free(p);
}

/* ---- fallback: the fonts Apple's cascade gives, by block (observed, fonts repository tests/ctfallback.c) ---- */
CTFontRef ct_font_fallback(CTFontRef font, hb_codepoint_t c)
{
    static const struct { hb_codepoint_t lo, hi; const char *name; } pref[] = {
        {0x0590, 0x05ff, "LucidaGrande"}, {0x0600, 0x06ff, "GeezaPro"}, {0x0750, 0x077f, "GeezaPro"}, {0x0900, 0x097f, "KohinoorDevanagari-Regular"},
        {0x0e00, 0x0e7f, "Thonburi"}, {0x3040, 0x30ff, "HiraginoSans-W3"}, {0xac00, 0xd7af, "AppleSDGothicNeo-Regular"}, {0x3000, 0x9fff, "PingFangSC-Regular"},
        {0x1f300, 0x1faff, "AppleColorEmoji"}, {0x2700, 0x27bf, "ZapfDingbatsITC"}, {0x2000, 0x2bff, "AppleSymbols"}, {0x1d400, 0x1d7ff, "STIXTwoMath-Regular"},
    };
    ct_face *f = NULL, *l = last_resort();
    if (l && ct_face_has(l, c)) f = l;
    for (unsigned i = 0; i < sizeof pref / sizeof pref[0] && !f; i++) {
        if (c < pref[i].lo || c > pref[i].hi) continue;
        CFStringRef n = CFStringCreateWithCString(NULL, pref[i].name, kCFStringEncodingUTF8);
        ct_face *x = ct_face_by_name(n);
        CFRelease(n);
        if (x && ct_face_has(x, c)) f = x;
    }
    if (!f) {
        CFArrayRef a = ct_faces_all();
        for (CFIndex i = 0; i < CFArrayGetCount(a) && !f; i++) {
            ct_face *x = (ct_face *)CFArrayGetValueAtIndex(a, i);
            if (!x->italic && !x->bold && x->instance < 0 && !CFStringFind(x->ps, CFSTR("LastResort"), 0).length && ct_face_has(x, c)) f = x;
        }
    }
    return f ? ct_font_new(f, font->size, &font->matrix, NULL) : NULL;
}

CTFontRef CTFontCreateForStringWithLanguage(CTFontRef currentFont, CFStringRef string, CFRange range, CFStringRef language)
{
    if (!currentFont || !string) return NULL;
    CFIndex end = range.location + range.length;
    for (CFIndex i = range.location; i < end; i++) {
        hb_codepoint_t c = CFStringGetCharacterAtIndex(string, i), g;
        if ((c & 0xfc00) == 0xd800 && i + 1 < end) c = 0x10000 + ((c & 0x3ff) << 10) + (CFStringGetCharacterAtIndex(string, ++i) & 0x3ff);
        if (c < 0x20 || hb_font_get_nominal_glyph(currentFont->hb, c, &g)) continue;
        CTFontRef r = ct_font_fallback(currentFont, c);
        if (r) return r;
    }
    return (CTFontRef)CFRetain(currentFont);
}
CTFontRef CTFontCreateForString(CTFontRef currentFont, CFStringRef string, CFRange range)
{
    return CTFontCreateForStringWithLanguage(currentFont, string, range, NULL);
}

CGFloat CTFontGetWeight(CTFontRef f)
{
    CFDictionaryRef t = f ? CTFontCopyTraits(f) : NULL;
    double w = 0;
    if (t) { CFNumberGetValue(CFDictionaryGetValue(t, kCTFontWeightTrait), kCFNumberDoubleType, &w); CFRelease(t); }
    return w;
}

/* the CGFont of a font that is the only face of its file; CoreGraphics takes no face index */
CGFontRef CTFontCopyGraphicsFont(CTFontRef f, CTFontDescriptorRef *attributes)
{
    if (attributes) *attributes = NULL;
    if (!f) return NULL;
    CGFontRef r = CGFontCreateWithFontName(f->face->ps);
    if (!r) {
        hb_blob_t *b = hb_face_reference_blob(f->face->face);
        unsigned n;
        const char *p = hb_blob_get_data(b, &n);
        CFDataRef d = n ? CFDataCreate(NULL, (const UInt8 *)p, n) : NULL;
        CGDataProviderRef pr = d ? CGDataProviderCreateWithCFData(d) : NULL;
        if (pr) { r = CGFontCreateWithDataProvider(pr); CGDataProviderRelease(pr); }
        if (d) CFRelease(d);
        hb_blob_destroy(b);
    }
    return r;
}
CTFontRef CTFontCreateWithGraphicsFont(CGFontRef graphicsFont, CGFloat size, const CGAffineTransform *matrix, CTFontDescriptorRef attributes)
{
    if (!graphicsFont) return NULL;
    CFStringRef n = CGFontCopyPostScriptName(graphicsFont);
    ct_face *face = n ? ct_face_by_name(n) : NULL;
    if (n) CFRelease(n);
    return face ? ct_font_new(face, size, matrix, attributes ? attributes->attrs : NULL) : NULL;
}

CFArrayRef CTFontCopyDefaultCascadeListForLanguages(CTFontRef font, CFArrayRef languagePrefList)
{
    static const hb_codepoint_t sample[] = { 'A', 0x5d0, 0x627, 0x915, 0xe01, 0x3042, 0x4e00, 0xac00, 0x1f600, 0x2192, 0x2713 };
    if (!font) return NULL;
    CFMutableArrayRef a = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    ct_face *seen[12];
    int n = 0;
    for (unsigned i = 0; i < sizeof sample / sizeof sample[0]; i++) {
        CTFontRef f = ct_font_fallback(font, sample[i]);
        if (!f) continue;
        int k = 0;
        while (k < n && seen[k] != f->face) k++;
        if (k == n) {
            seen[n++] = f->face;
            CTFontDescriptorRef d = CTFontCopyFontDescriptor(f);
            CFArrayAppendValue(a, d);
            CFRelease(d);
        }
        CFRelease(f);
    }
    return a;
}
