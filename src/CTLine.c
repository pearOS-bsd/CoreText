/* CTRunDelegate, CTRun, CTLine: bidi (ICU), shaping (HarfBuzz).  BSD-2-Clause. */
#include "ct_int.h"
#include "ct_icu.h"
#include <limits.h>

/* ---- run delegates ---- */
struct __CTRunDelegate { ct_cfbase base; CTRunDelegateCallbacks cb; void *ref; };
CFTypeID CTRunDelegateGetTypeID(void) { return ct_typeid(CT_RUNDELEGATE); }
void ct_rundelegate_fin(void *o) { struct __CTRunDelegate *d = o; if (d->cb.dealloc) d->cb.dealloc(d->ref); }
CTRunDelegateRef CTRunDelegateCreate(const CTRunDelegateCallbacks *callbacks, void *refCon)
{
    if (!callbacks) return NULL;
    struct __CTRunDelegate *d = ct_new(CT_RUNDELEGATE, sizeof *d);
    d->cb = *callbacks;
    d->ref = refCon;
    return d;
}
void *CTRunDelegateGetRefCon(CTRunDelegateRef d) { return d ? d->ref : NULL; }

/* ---- runs ---- */
CFTypeID CTRunGetTypeID(void) { return ct_typeid(CT_RUN); }
void ct_run_fin(void *o)
{
    struct __CTRun *r = o;
    if (r->font) CFRelease(r->font);
    if (r->attrs) CFRelease(r->attrs);
    free(r->glyphs); free(r->positions); free(r->advances); free(r->indices); free(r->kern); free(r->shift);
}

/* ---- shaping ---- */
typedef struct { CGGlyph g; CFIndex index; double x, y, adv; } glyph;
typedef struct {
    CFDictionaryRef attrs;      /* borrowed */
    CTFontRef font;             /* retained: the font used, which may be a fallback */
    CFIndex start, len;         /* in the string */
    int level;
    glyph *gl;
    CFIndex n;
} seg;

typedef struct { seg *s; CFIndex n, cap; } segs;

static double number(CFDictionaryRef d, CFStringRef k, double fallback)
{
    CFTypeRef v = d ? CFDictionaryGetValue(d, k) : NULL;
    double r = fallback;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue(v, kCFNumberDoubleType, &r);
    return r;
}

static int is_break_char(UniChar c) { return c == '\n' || c == '\r' || c == 0x2028 || c == 0x2029 || c == 0x85; }

static seg *push(segs *l)
{
    if (l->n == l->cap) { l->cap = l->cap ? l->cap * 2 : 8; l->s = realloc(l->s, l->cap * sizeof *l->s); }
    seg *s = &l->s[l->n++];
    memset(s, 0, sizeof *s);
    return s;
}

/* one stretch of one font, script and level */
/* Measured: glyph info applies when the whole range that carries it reads as its base string; the range then becomes
 * that one glyph. */
static int substituted(seg *s, const UniChar *text)
{
    const struct __CTGlyphInfo *g = s->attrs ? CFDictionaryGetValue(s->attrs, kCTGlyphInfoAttributeName) : NULL;
    if (!g || CFGetTypeID((CFTypeRef)g) != ct_typeid(CT_GLYPHINFO) || CFStringGetLength(g->string) != s->len) return 0;
    for (CFIndex i = 0; i < s->len; i++) if (CFStringGetCharacterAtIndex(g->string, i) != text[s->start + i]) return 0;
    double kern = number(s->attrs, kCTKernAttributeName, 0);
    s->n = 1;
    s->gl = calloc(1, sizeof *s->gl);
    s->gl->g = g->glyph;
    s->gl->index = s->start;
    s->gl->adv = ct_font_advance(s->font, g->glyph) + kern + number(s->attrs, kCTTrackingAttributeName, 0);
    return 1;
}

static void shape(seg *s, const UniChar *text, CFIndex length, hb_script_t script)
{
    CTFontRef f = s->font;
    if (substituted(s, text)) return;
    CTRunDelegateRef deleg = s->attrs ? (CTRunDelegateRef)CFDictionaryGetValue(s->attrs, kCTRunDelegateAttributeName) : NULL;
    if (deleg) {
        s->n = s->len;
        s->gl = calloc(s->n, sizeof *s->gl);
        for (CFIndex i = 0; i < s->len; i++) {
            CFIndex k = (s->level & 1) ? s->len - 1 - i : i;
            s->gl[i].index = s->start + k;
            s->gl[i].adv = deleg->cb.getWidth ? deleg->cb.getWidth(deleg->ref) : 0;
        }
        return;
    }
    hb_buffer_t *b = hb_buffer_create();
    hb_buffer_add_utf16(b, text, (int)length, (unsigned)s->start, (int)s->len);
    hb_buffer_set_direction(b, (s->level & 1) ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
    hb_buffer_set_script(b, script);
    CFStringRef lang = s->attrs ? CFDictionaryGetValue(s->attrs, kCTLanguageAttributeName) : NULL;
    char tag[32];
    if (lang && CFStringGetCString(lang, tag, sizeof tag, kCFStringEncodingASCII)) hb_buffer_set_language(b, hb_language_from_string(tag, -1));
    else hb_buffer_set_language(b, hb_language_from_string("en", -1));
    hb_buffer_set_cluster_level(b, HB_BUFFER_CLUSTER_LEVEL_CHARACTERS);
    hb_feature_t feat[40];
    unsigned nf = 0;
    ct_features_from_attributes(f->attrs, feat, &nf, 32);
    double kern = number(s->attrs, kCTKernAttributeName, NAN);
    if (kern == 0) feat[nf++] = (hb_feature_t){ HB_TAG('k', 'e', 'r', 'n'), 0, 0, (unsigned)-1 };
    double tracking = number(s->attrs, kCTTrackingAttributeName, 0);
    double lig = number(s->attrs, kCTLigatureAttributeName, 1);
    if (lig == 0 || tracking != 0) {      /* a kern value of its own keeps the ligatures */
        feat[nf++] = (hb_feature_t){ HB_TAG('l', 'i', 'g', 'a'), 0, 0, (unsigned)-1 };
        feat[nf++] = (hb_feature_t){ HB_TAG('c', 'l', 'i', 'g'), 0, 0, (unsigned)-1 };
    }
    hb_font_set_ptem(f->hb, (float)f->size);
    hb_shape(f->hb, b, feat, nf);
    unsigned n;
    hb_glyph_info_t *info = hb_buffer_get_glyph_infos(b, &n);
    hb_glyph_position_t *pos = hb_buffer_get_glyph_positions(b, &n);
    s->n = n;
    s->gl = calloc(n ? n : 1, sizeof *s->gl);
    for (unsigned i = 0; i < n; i++) {
        glyph *g = &s->gl[i];
        g->g = (CGGlyph)info[i].codepoint;
        g->index = info[i].cluster;
        g->x = pos[i].x_offset * f->scale;
        g->y = pos[i].y_offset * f->scale;
        g->adv = ct_font_advance_units(f, g->g, pos[i].x_advance) * f->scale + (isnan(kern) ? 0 : kern) + tracking;
        UniChar c = text[info[i].cluster];
        if (is_break_char(c) || c == '\t') {
            hb_codepoint_t sp = 0;
            hb_font_get_nominal_glyph(f->hb, ' ', &sp);
            g->g = (CGGlyph)sp;
            g->x = g->y = 0;
            if (c != '\t') g->adv = 0;
        }
    }
    hb_buffer_destroy(b);
}

static CTFontRef font_of(CFDictionaryRef attrs)
{
    CTFontRef f = attrs ? (CTFontRef)CFDictionaryGetValue(attrs, kCTFontAttributeName) : NULL;
    return f && CFGetTypeID(f) == ct_typeid(CT_FONT) ? (CTFontRef)CFRetain(f) : ct_font_default();
}

/* Segments of [start, start+len) in logical order.  text is the whole string, levels are per unit of the range. */
static void itemize(CFAttributedStringRef str, const UniChar *text, CFIndex length, CFRange r, const uint8_t *levels, segs *out)
{
    hb_unicode_funcs_t *uf = hb_unicode_funcs_get_default();
    CFIndex i = r.location, end = r.location + r.length;
    while (i < end) {
        CFRange eff;
        CFDictionaryRef attrs = CFAttributedStringGetAttributesAndLongestEffectiveRange(str, i, CFRangeMake(i, end - i), &eff);
        CFIndex aend = eff.location + eff.length;
        CTFontRef base = font_of(attrs);
        while (i < aend) {
            CTFontRef use = NULL;
            hb_script_t script = HB_SCRIPT_COMMON;
            int level = levels[i - r.location];
            CFIndex j = i;
            while (j < aend && levels[j - r.location] == level) {
                hb_codepoint_t c = text[j], g;
                CFIndex w = 1;
                if ((c & 0xfc00) == 0xd800 && j + 1 < aend && (text[j + 1] & 0xfc00) == 0xdc00) { c = 0x10000 + ((c & 0x3ff) << 10) + (text[j + 1] & 0x3ff); w = 2; }
                hb_script_t sc = hb_unicode_script(uf, c);
                int neutral = sc == HB_SCRIPT_COMMON || sc == HB_SCRIPT_INHERITED;
                /* marks, joiners and controls stay with what precedes them */
                int sticky = sc == HB_SCRIPT_INHERITED || c == 0x200c || c == 0x200d || (c >= 0xfe00 && c <= 0xfe0f) || c < 0x20;
                CTFontRef want = NULL;
                if (sticky && use) want = use;
                else if (hb_font_get_nominal_glyph(base->hb, c, &g) || c < 0x20 || is_break_char(c)) want = base;
                else if (use && use != base && hb_font_get_nominal_glyph(use->hb, c, &g)) want = use;
                if (!want) {
                    CTFontRef fb = ct_font_fallback(base, c);
                    if (!fb) want = base;
                    else if (use && fb->face == use->face) { want = use; CFRelease(fb); }
                    else {
                        if (use) { CFRelease(fb); break; }
                        use = fb;
                        want = fb;
                    }
                }
                if (use && want != use) break;
                if (!neutral) {
                    if (script != HB_SCRIPT_COMMON && sc != script) break;
                    script = sc;
                }
                if (!use) use = (CTFontRef)CFRetain(want);
                j += w;
            }
            seg *s = push(out);
            s->attrs = attrs;
            s->font = use ? use : (CTFontRef)CFRetain(base);
            s->start = i;
            s->len = j - i;
            s->level = level;
            shape(s, text, length, script);
            i = j;
        }
        CFRelease(base);
    }
}

static void add_run(struct __CTLine *l, seg **s, CFIndex count, double *x, const ct_para *para)
{
    seg *first = s[0];
    struct __CTRun *r = ct_new(CT_RUN, sizeof *r);
    CFIndex n = 0, lo = first->start, hi = first->start + first->len;
    for (CFIndex k = 0; k < count; k++) {
        n += s[k]->n;
        if (s[k]->start < lo) lo = s[k]->start;
        if (s[k]->start + s[k]->len > hi) hi = s[k]->start + s[k]->len;
    }
    r->count = n;
    r->glyphs = calloc(n + 1, sizeof *r->glyphs);
    r->positions = calloc(n + 1, sizeof *r->positions);
    r->advances = calloc(n + 1, sizeof *r->advances);
    r->indices = calloc(n + 1, sizeof *r->indices);
    r->range = CFRangeMake(lo, hi - lo);
    r->font = (CTFontRef)CFRetain(first->font);
    r->text_matrix = first->font->matrix;
    CFMutableDictionaryRef a = first->attrs ? CFDictionaryCreateMutableCopy(NULL, 0, first->attrs)
                                            : CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(a, kCTFontAttributeName, first->font);
    r->attrs = a;
    r->status = (first->level & 1) ? kCTRunStatusRightToLeft : kCTRunStatusNoStatus;
    if (!CGAffineTransformIsIdentity(r->text_matrix)) r->status |= kCTRunStatusHasNonIdentityMatrix;
    double base_offset = number(first->attrs, kCTBaselineOffsetAttributeName, 0);
    CTRunDelegateRef deleg = first->attrs ? (CTRunDelegateRef)CFDictionaryGetValue(first->attrs, kCTRunDelegateAttributeName) : NULL;
    r->kern = calloc(n + 1, sizeof *r->kern);
    r->shift = calloc(n + 1, sizeof *r->shift);
    CFIndex out = 0;
    double start_x = *x;
    for (CFIndex k = 0; k < count; k++) {
        for (CFIndex i = 0; i < s[k]->n; i++, out++) {
            const glyph *g = &s[k]->gl[i];
            double adv = g->adv;
            UniChar c = CFStringGetCharacterAtIndex(CFAttributedStringGetString(l->string), g->index);
            if (c == '\t') {
                double next = -1;
                for (CFIndex t = 0; para->tabs && t < CFArrayGetCount(para->tabs); t++) {
                    double p = CTTextTabGetLocation(CFArrayGetValueAtIndex(para->tabs, t));
                    if (p > *x) { next = p; break; }
                }
                if (next < 0) {
                    double step = para->tab_interval > 0 ? para->tab_interval : 28;
                    next = (floor(*x / step) + 1) * step;
                }
                adv = next - *x;
            } else if (!deleg && !is_break_char(c)) r->kern[out] = adv - ct_font_advance(first->font, g->g);
            r->glyphs[out] = g->g;
            r->indices[out] = g->index;
            r->shift[out] = g->x;
            /* a private bit of Apple's: OpenType positioning moved a glyph off the pen */
            if ((g->x != 0 || g->y != 0) && hb_ot_layout_has_positioning(hb_font_get_face(first->font->hb))) r->status |= 1 << 4;
            r->positions[out] = CGPointMake(*x + g->x, g->y + base_offset);
            *x += adv;
        }
    }
    /* an advance is the way to the next glyph's position (Apple's kerned and mark-carrying advances) */
    for (CFIndex i = 0; i < n; i++)
        r->advances[i] = CGSizeMake((i + 1 < n ? r->positions[i + 1].x : *x) - (i ? r->positions[i].x : start_x), 0);
    int up = 0, down = 0;
    for (CFIndex i = 1; i < n; i++) { if (r->indices[i] > r->indices[i - 1]) up = 1; if (r->indices[i] < r->indices[i - 1]) down = 1; }
    if ((first->level & 1) ? up : down) r->status |= kCTRunStatusNonMonotonic;
    double asc = first->font->ascent + base_offset, desc = first->font->descent - base_offset, lead = first->font->leading;
    if (deleg) {
        asc = deleg->cb.getAscent ? deleg->cb.getAscent(deleg->ref) : 0;
        desc = deleg->cb.getDescent ? deleg->cb.getDescent(deleg->ref) : 0;
        lead = 0;
    }
    if (asc > l->ascent) l->ascent = asc;
    if (desc > l->descent) l->descent = desc;
    if (lead > l->leading) l->leading = lead;
    l->glyph_count += n;
    CFArrayAppendValue(l->runs, r);
    CFRelease(r);
}

CFTypeID CTLineGetTypeID(void) { return ct_typeid(CT_LINE); }
void ct_line_fin(void *o) { struct __CTLine *l = o; CFRelease(l->string); CFRelease(l->runs); }

static uint8_t paragraph_level(const ct_para *p)
{
    return p->direction == kCTWritingDirectionLeftToRight ? 0 : p->direction == kCTWritingDirectionRightToLeft ? 1 : CT_UBIDI_DEFAULT_LTR;
}

CTLineRef ct_line_make(CFAttributedStringRef str, CFRange r)
{
    if (!str) return NULL;
    CFStringRef s = CFAttributedStringGetString(str);
    CFIndex length = CFStringGetLength(s);
    if (r.location < 0 || r.location > length) r.location = length;
    if (r.length <= 0 || r.location + r.length > length) r.length = length - r.location;
    struct __CTLine *l = ct_new(CT_LINE, sizeof *l);
    l->string = CFRetain(str);
    l->runs = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    l->range = r;
    if (!r.length) return l;
    UniChar *text = malloc(length * sizeof *text);
    CFStringGetCharacters(s, CFRangeMake(0, length), text);
    ct_para para;
    ct_para_of(str, r.location, &para);
    uint8_t *levels = calloc(r.length, 1);
    int status = 0;
    UBiDi *bidi = ubidi_open();
    ubidi_setPara(bidi, text + r.location, (int32_t)r.length, paragraph_level(&para), NULL, &status);
    if (status <= 0) {
        const uint8_t *lv = ubidi_getLevels(bidi, &status);
        if (lv && status <= 0) memcpy(levels, lv, r.length);
        l->rtl = ubidi_getParaLevel(bidi) & 1;
    }
    ubidi_close(bidi);
    segs g = { 0 };
    itemize(str, text, length, r, levels, &g);

    /* visual order (UAX 9, rule L2) */
    seg **v = malloc(g.n * sizeof *v);
    int max = 0, min_odd = 127;
    for (CFIndex i = 0; i < g.n; i++) {
        v[i] = &g.s[i];
        if (v[i]->level > max) max = v[i]->level;
        if ((v[i]->level & 1) && v[i]->level < min_odd) min_odd = v[i]->level;
    }
    for (int level = max; level >= min_odd; level--)
        for (CFIndex i = 0; i < g.n; i++) {
            if (v[i]->level < level) continue;
            CFIndex j = i;
            while (j + 1 < g.n && v[j + 1]->level >= level) j++;
            for (CFIndex a = i, b = j; a < b; a++, b--) { seg *t = v[a]; v[a] = v[b]; v[b] = t; }
            i = j;
        }
    /* neighbours with the same font, attributes and direction are one run */
    double x = 0;
    for (CFIndex i = 0; i < g.n;) {
        CFIndex j = i + 1;
        while (j < g.n && v[j]->attrs == v[i]->attrs && v[j]->font->face == v[i]->font->face && v[j]->level == v[i]->level
               && (v[j]->start == v[j - 1]->start + v[j - 1]->len || v[j]->start + v[j]->len == v[j - 1]->start)) j++;
        add_run(l, v + i, j - i, &x, &para);
        i = j;
    }
    l->width = x;
    /* white space at the logical end */
    CFIndex first_ws = r.location + r.length;
    while (first_ws > r.location && CFCharacterSetIsCharacterMember(CFCharacterSetGetPredefined(kCFCharacterSetWhitespaceAndNewline), text[first_ws - 1])) first_ws--;
    for (CFIndex i = 0; i < CFArrayGetCount(l->runs); i++) {
        CTRunRef run = CFArrayGetValueAtIndex(l->runs, i);
        for (CFIndex k = 0; k < run->count; k++) if (run->indices[k] >= first_ws) l->trailing += run->advances[k].width;
    }
    for (CFIndex i = 0; i < g.n; i++) { CFRelease(g.s[i].font); free(g.s[i].gl); }
    free(g.s); free(v); free(levels); free(text);
    return l;
}

CTLineRef CTLineCreateWithAttributedString(CFAttributedStringRef attrString)
{
    return attrString ? ct_line_make(attrString, CFRangeMake(0, CFAttributedStringGetLength(attrString))) : NULL;
}

CFIndex CTLineGetGlyphCount(CTLineRef l) { return l ? l->glyph_count : 0; }
CFArrayRef CTLineGetGlyphRuns(CTLineRef l) { return l ? l->runs : NULL; }
CFRange CTLineGetStringRange(CTLineRef l) { return l ? l->range : CFRangeMake(0, 0); }

double CTLineGetTypographicBounds(CTLineRef l, CGFloat *ascent, CGFloat *descent, CGFloat *leading)
{
    if (ascent) *ascent = l ? l->ascent : 0;
    if (descent) *descent = l ? l->descent : 0;
    if (leading) *leading = l ? l->leading : 0;
    return l ? l->width : 0;
}
double CTLineGetTrailingWhitespaceWidth(CTLineRef l) { return l ? l->trailing : 0; }

double CTLineGetPenOffsetForFlush(CTLineRef l, CGFloat flushFactor, double flushWidth)
{
    if (!l) return 0;
    double f = flushFactor < 0 ? 0 : flushFactor > 1 ? 1 : flushFactor;
    double room = flushWidth - (l->width - l->trailing);
    double r = room * f;
    if (l->rtl) r -= l->trailing;
    return r;
}

static CGRect run_image_bounds(CTRunRef r, CFRange range)
{
    CGRect all = CGRectNull;
    CFIndex end = range.length ? range.location + range.length : r->count;
    for (CFIndex i = range.location; i < end && i < r->count; i++) {
        CGRect b;
        CTFontGetBoundingRectsForGlyphs(r->font, kCTFontOrientationHorizontal, &r->glyphs[i], &b, 1);
        if (b.size.width <= 0 || b.size.height <= 0) continue;
        b.origin.x += r->positions[i].x;
        b.origin.y += r->positions[i].y;
        all = CGRectUnion(all, b);
    }
    return all;
}

CGRect CTLineGetImageBounds(CTLineRef l, CGContextRef context)
{
    if (!l) return CGRectNull;
    CGRect all = CGRectNull;
    for (CFIndex i = 0; i < CFArrayGetCount(l->runs); i++) all = CGRectUnion(all, run_image_bounds(CFArrayGetValueAtIndex(l->runs, i), CFRangeMake(0, 0)));
    if (!l->glyph_count) return CGRectZero;
    if (context && !CGRectIsNull(all)) {
        CGPoint p = CGContextGetTextPosition(context);
        all = CGRectOffset(all, p.x, p.y);
    }
    return all;
}

CGRect CTLineGetBoundsWithOptions(CTLineRef l, CTLineBoundsOptions options)
{
    if (!l) return CGRectNull;
    if (options & kCTLineBoundsUseGlyphPathBounds) return CTLineGetImageBounds(l, NULL);
    double asc = l->ascent, desc = l->descent, lead = (options & kCTLineBoundsExcludeTypographicLeading) ? 0 : l->leading;
    double w = l->width;
    if (options & kCTLineBoundsUseOpticalBounds) w -= l->trailing;
    return CGRectMake(0, -desc - lead, w, asc + desc + lead);
}

/* the caret offset before string index `index`; a cluster of several units is divided evenly */
/* Carets work on clusters.  A cluster starts at a string index that has a glyph and is not a combining mark, and
 * runs to the next such index; a ligature's cluster holds several characters, which share its width evenly. */
struct cluster { CFIndex from, to; double x, w; int rtl; };

static int is_mark(CFStringRef s, CFIndex i)
{
    UniChar u = CFStringGetCharacterAtIndex(s, i);
    return (u >= 0xdc00 && u <= 0xdfff) || CFCharacterSetIsCharacterMember(CFCharacterSetGetPredefined(kCFCharacterSetNonBase), u);
}

/* the cluster that holds index; 0 when no glyph stands for it */
static int cluster_at(CTLineRef l, CFIndex index, struct cluster *out)
{
    CFStringRef s = CFAttributedStringGetString(l->string);
    CFIndex from = -1, to = l->range.location + l->range.length;
    for (CFIndex i = 0; i < CFArrayGetCount(l->runs); i++) {
        CTRunRef r = CFArrayGetValueAtIndex(l->runs, i);
        for (CFIndex k = 0; k < r->count; k++) {
            CFIndex c = r->indices[k];
            if (is_mark(s, c) && c > l->range.location) continue;
            if (c <= index && c > from) from = c;
            if (c > index && c < to) to = c;
        }
    }
    if (from < 0) return 0;
    *out = (struct cluster){ from, to, 0, 0, 0 };
    int found = 0;
    for (CFIndex i = 0; i < CFArrayGetCount(l->runs); i++) {
        CTRunRef r = CFArrayGetValueAtIndex(l->runs, i);
        int back = (r->status & kCTRunStatusRightToLeft) != 0;
        for (CFIndex k = 0; k < r->count; k++) {
            CFIndex c = r->indices[k];
            if (c < from || c >= to) continue;
            /* half of a kern belongs to each side of it; right to left, the edges are the pen's */
            /* left to right: half way between the end of the previous glyph's own advance and this glyph */
            double at = back ? r->positions[k].x - r->shift[k] : r->positions[k].x;
            if (!back && k && r->kern[k - 1] != 0) at = (at + r->positions[k - 1].x + ct_font_advance(r->font, r->glyphs[k - 1])) / 2;
            double wide = back ? ct_font_advance(r->font, r->glyphs[k]) + r->kern[k] / 2 : r->advances[k].width;
            if (!found || at < out->x) out->x = at;
            out->w += wide;
            out->rtl = back;
            found = 1;
        }
    }
    return found;
}

/* characters (as a reader counts them) from the cluster's start up to, not including, index */
static CFIndex parts(CFStringRef s, CFIndex from, CFIndex index)
{
    CFIndex n = 0;
    for (CFIndex i = from; i < index;) {
        CFRange c = CFStringGetRangeOfComposedCharactersAtIndex(s, i);
        n++;
        i = c.location + c.length > i ? c.location + c.length : i + 1;
    }
    return n;
}

double CTLineGetOffsetForStringIndex(CTLineRef l, CFIndex index, CGFloat *secondaryOffset)
{
    double off = 0;
    if (l) {
        CFIndex end = l->range.location + l->range.length;
        CFStringRef str = l->range.length ? CFAttributedStringGetString(l->string) : NULL;
        int inside = 0;
        /* an index at a combining mark reads as the next character; measured: 0 when there is none */
        while (str && index > l->range.location && index < end && is_mark(str, index)) index++, inside = 1;
        struct cluster c;
        if (index >= end) off = l->rtl || inside ? 0 : l->width;
        else if (str && cluster_at(l, index, &c)) {
            CFIndex all = parts(str, c.from, c.to);
            double part = all ? (double)parts(str, c.from, index) / all : 0;
            off = c.rtl ? c.x + c.w * (1 - part) : c.x + c.w * part;
        }
    }
    if (secondaryOffset) *secondaryOffset = off;
    return off;
}

/* The cluster under the position (the nearest one outside the line), then the closest of its edges. */
CFIndex CTLineGetStringIndexForPosition(CTLineRef l, CGPoint position)
{
    if (!l || !l->range.length) return kCFNotFound;
    CFStringRef s = CFAttributedStringGetString(l->string);
    CFIndex end = l->range.location + l->range.length;
    struct cluster best = { 0, 0, 0, 0, 0 };
    double away = -1;
    /* measured: past the end of a line that ends in a line break, the index after the break */
    if (!l->rtl && position.x > l->width && CFCharacterSetIsCharacterMember(CFCharacterSetGetPredefined(kCFCharacterSetNewline), CFStringGetCharacterAtIndex(s, end - 1))) return end;
    for (CFIndex i = l->range.location; i < end;) {
        struct cluster c;
        if (!cluster_at(l, i, &c)) { i++; continue; }
        double d = position.x < c.x ? c.x - position.x : position.x > c.x + c.w ? position.x - c.x - c.w : 0;
        if (c.w > 0 && (away < 0 || d < away)) { best = c; away = d; }
        i = c.to > i ? c.to : i + 1;
    }
    if (away < 0) return l->range.location;
    CFIndex all = parts(s, best.from, best.to);
    double t = all ? (position.x - best.x) / best.w * all : 0;
    CFIndex k = (CFIndex)floor(t + 0.5);
    if (k < 0) k = 0;
    if (k > all) k = all;
    if (best.rtl) k = all - k;
    CFIndex at = best.from;
    while (k-- > 0 && at < best.to) {
        CFRange c = CFStringGetRangeOfComposedCharactersAtIndex(s, at);
        at = c.location + c.length > at ? c.location + c.length : at + 1;
    }
    return at < best.to ? at : best.to;
}

void CTLineDraw(CTLineRef line, CGContextRef context)
{
    if (!line || !context) return;
    CGPoint at = CGContextGetTextPosition(context);
    for (CFIndex i = 0; i < CFArrayGetCount(line->runs); i++) CTRunDraw(CFArrayGetValueAtIndex(line->runs, i), context, CFRangeMake(0, 0));
    CGContextSetTextPosition(context, at.x + line->width, at.y);
}

/* a run of the glyphs of `r` whose indices are in [lo, hi), moved to x; NULL when there are none */
static struct __CTRun *slice(CTRunRef r, CFIndex lo, CFIndex hi, double *x)
{
    CFIndex n = 0;
    for (CFIndex i = 0; i < r->count; i++) if (r->indices[i] >= lo && r->indices[i] < hi) n++;
    if (!n) return NULL;
    struct __CTRun *o = ct_new(CT_RUN, sizeof *o);
    o->count = n;
    o->glyphs = calloc(n, sizeof *o->glyphs);
    o->positions = calloc(n, sizeof *o->positions);
    o->advances = calloc(n, sizeof *o->advances);
    o->indices = calloc(n, sizeof *o->indices);
    o->kern = calloc(n, sizeof *o->kern);
    o->shift = calloc(n, sizeof *o->shift);
    o->font = (CTFontRef)CFRetain(r->font);
    o->attrs = CFRetain(r->attrs);
    o->status = r->status;
    o->text_matrix = r->text_matrix;
    CFIndex a = r->range.location > lo ? r->range.location : lo, b = r->range.location + r->range.length < hi ? r->range.location + r->range.length : hi;
    o->range = CFRangeMake(a, b - a);
    for (CFIndex i = 0, k = 0; i < r->count; i++) {
        if (r->indices[i] < lo || r->indices[i] >= hi) continue;
        /* Right to left, a kern moves the glyph on the right of the pair off the pen, and the advance before it says so;
         * a cut that drops the left one keeps the move and narrows the run, not its advance (measured). */
        if (!k && (r->status & kCTRunStatusRightToLeft) && r->shift[i] != 0) {
            *x += r->shift[i];
            o->opened = r->shift[i];
        }
        o->glyphs[k] = r->glyphs[i];
        o->indices[k] = r->indices[i];
        o->advances[k] = r->advances[i];
        o->kern[k] = r->kern[i];
        o->shift[k] = r->shift[i];
        o->positions[k] = CGPointMake(*x, r->positions[i].y);
        *x += r->advances[i].width;
        k++;
    }
    return o;
}

static void take(struct __CTLine *l, struct __CTRun *r)
{
    if (!r) return;
    if (r->font->ascent > l->ascent) l->ascent = r->font->ascent;
    if (r->font->descent > l->descent) l->descent = r->font->descent;
    if (r->font->leading > l->leading) l->leading = r->font->leading;
    l->glyph_count += r->count;
    CFArrayAppendValue(l->runs, r);
    CFRelease(r);
}

/* removed: where the cut fell, for the calls that ask for the token once it is known */
static CTLineRef truncated(CTLineRef line, double width, CTLineTruncationType type, CTLineRef token, CFRange *removed)
{
    if (!line) return NULL;
    if (!line->range.length) return NULL;
    if (line->width - line->trailing <= width) return (CTLineRef)CFRetain(line);
    double tw = token ? token->width : 0;
    if (width <= 0 || width < tw) return NULL;
    CFStringRef s = CFAttributedStringGetString(line->string);
    CFIndex from = line->range.location, to = from + line->range.length;
    double *adv = calloc(line->range.length + 1, sizeof *adv);
    for (CFIndex i = 0; i < CFArrayGetCount(line->runs); i++) {
        CTRunRef r = CFArrayGetValueAtIndex(line->runs, i);
        for (CFIndex k = 0; k < r->count; k++) adv[r->indices[k] - from] += r->advances[k].width;
    }
    /* [from, head) and [tail, to) stay; in the middle each side has half of the room */
    /* a cut that reaches the end of the line lets its trailing white space hang out of the width (measured) */
    double room = width - tw + (type == kCTLineTruncationStart ? 0 : line->trailing);
    double hroom = type == kCTLineTruncationStart ? 0 : type == kCTLineTruncationEnd ? room : room / 2;
    double troom = type == kCTLineTruncationStart ? room : type == kCTLineTruncationEnd ? 0 : room / 2;
    CFIndex head = from, tail = to;
    for (double used = 0; head < to;) {
        CFRange c = CFStringGetRangeOfComposedCharactersAtIndex(s, head);
        double w = 0;
        for (CFIndex i = c.location; i < c.location + c.length && i < to; i++) w += adv[i - from];
        if (used + w > hroom) break;
        used += w;
        head = c.location + c.length;
    }
    for (double used = 0; tail > head;) {
        CFRange c = CFStringGetRangeOfComposedCharactersAtIndex(s, tail - 1);
        double w = 0;
        for (CFIndex i = c.location; i < tail; i++) w += adv[i - from];
        /* white space at the end of the line takes no room */
        if (CFCharacterSetIsCharacterMember(CFCharacterSetGetPredefined(kCFCharacterSetWhitespaceAndNewline), CFStringGetCharacterAtIndex(s, c.location))) {
            CFIndex e = tail;
            while (e < to && CFCharacterSetIsCharacterMember(CFCharacterSetGetPredefined(kCFCharacterSetWhitespaceAndNewline), CFStringGetCharacterAtIndex(s, e))) e++;
            if (e == to) w = 0;
        }
        if (used + w > troom) break;
        used += w;
        tail = c.location;
    }
    CFCharacterSetRef ws = CFCharacterSetGetPredefined(kCFCharacterSetWhitespaceAndNewline);
    while (head > from && CFCharacterSetIsCharacterMember(ws, CFStringGetCharacterAtIndex(s, head - 1))) head--;
    while (tail < to && CFCharacterSetIsCharacterMember(ws, CFStringGetCharacterAtIndex(s, tail))) tail++;
    free(adv);
    /* with no token something of the line has to stay, on both sides for a middle cut */
    if (!token && (type == kCTLineTruncationMiddle ? head == from || tail == to : head == from && tail == to)) return NULL;
    if (removed) *removed = CFRangeMake(head, tail - head);

    struct __CTLine *l = ct_new(CT_LINE, sizeof *l);
    l->string = CFRetain(line->string);
    l->runs = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    l->range = line->range;
    l->rtl = line->rtl;
    /* In visual order the token stands where the removed character next to what is kept was: the first removed one
     * for a cut at the end, the last removed one otherwise (measured on mixed-direction lines). */
    double x = 0;
    int placed = 0;
    CFIndex anchor = type == kCTLineTruncationEnd ? head : tail - 1;
    /* the token's range leaves out a line break that ends the line */
    CFIndex cut = tail - head;
    if (tail == to && cut > 1 && CFCharacterSetIsCharacterMember(CFCharacterSetGetPredefined(kCFCharacterSetNewline), CFStringGetCharacterAtIndex(s, to - 1))) cut--;
    for (CFIndex i = 0; i < CFArrayGetCount(line->runs); i++) {
        CTRunRef r = CFArrayGetValueAtIndex(line->runs, i);
        int back = (r->status & kCTRunStatusRightToLeft) != 0, here = 0;
        for (CFIndex k = 0; k < r->count; k++) here |= r->indices[k] == anchor;
        here |= anchor >= r->range.location && anchor < r->range.location + r->range.length;
        take(l, slice(r, back ? tail : from, back ? to : head, &x));
        if (here && !placed && token) {
            for (CFIndex j = 0; j < CFArrayGetCount(token->runs); j++) {
                struct __CTRun *t = slice(CFArrayGetValueAtIndex(token->runs, j), 0, LONG_MAX, &x);
                if (!t) continue;
                for (CFIndex k = 0; k < t->count; k++) t->indices[k] = head;
                t->range = CFRangeMake(head, cut);
                if (back && type != kCTLineTruncationMiddle) t->status |= kCTRunStatusRightToLeft; /* the side of the run it stands by (measured) */
                take(l, t);
            }
            placed = 1;
        }
        take(l, slice(r, back ? from : tail, back ? head : to, &x));
    }
    l->trailing = type != kCTLineTruncationEnd && tail < to ? line->trailing : 0;
    l->width = x;
    return l;
}

CTLineRef CTLineCreateTruncatedLine(CTLineRef line, double width, CTLineTruncationType type, CTLineRef token)
{
    return truncated(line, width, type, token, NULL);
}

/* the attributes at a string index of a line */
static CFDictionaryRef attrs_at(CTLineRef line, CFIndex at)
{
    for (CFIndex i = 0; i < CFArrayGetCount(line->runs); i++) {
        CTRunRef r = CFArrayGetValueAtIndex(line->runs, i);
        if (at >= r->range.location && at < r->range.location + r->range.length) return r->attrs;
    }
    return CFArrayGetCount(line->runs) ? ((CTRunRef)CFArrayGetValueAtIndex(line->runs, 0))->attrs : NULL;
}

/* a line of one glyph run, to stand as a truncation token */
static CTLineRef token_of_run(CTLineRef line, CTRunRef r)
{
    struct __CTLine *t = ct_new(CT_LINE, sizeof *t);
    t->string = CFRetain(line->string);
    t->runs = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    double x = 0;
    take(t, slice(r, 0, LONG_MAX, &x));
    t->width = x;
    return t;
}

/* Measured: the caller is asked for a token for the range a cut with no token removes (the whole line when nothing
 * would stay), then once more if the cut made with that token removes another range.  The returned run is the caller's
 * +1.  No run means no token. */
static CTLineRef truncated_asking(CTLineRef line, double width, CTLineTruncationType type,
                                  CTRunRef (^ask)(CTLineRef, CFRange *, CFDictionaryRef))
{
    if (!line || width <= 0) return NULL;
    if (!line->range.length) return NULL;
    if (line->width - line->trailing <= width) return (CTLineRef)CFRetain(line);
    CFRange cut = line->range;
    CTLineRef plain = truncated(line, width, type, NULL, &cut);
    if (plain) CFRelease(plain);
    CTLineRef token = NULL;
    for (int pass = 0; ask && pass < 2; pass++) {
        CFRange r = cut;
        CTRunRef run = ask(line, &r, attrs_at(line, cut.location));
        if (token) CFRelease(token);
        token = run ? token_of_run(line, run) : NULL;
        if (run) CFRelease(run);
        if (!token || pass) break;
        CFRange again = line->range;
        CTLineRef t = truncated(line, width, type, token, &again);
        if (t) CFRelease(t);
        if (again.location == cut.location && again.length == cut.length) break;
        cut = again;
    }
    CTLineRef out = truncated(line, width, type, token, NULL);
    if (token) CFRelease(token);
    return out;
}

CTLineRef CTLineCreateTruncatedLineWithTokenHandler(CTLineRef, double, CTLineTruncationType,
                                                    CTRunRef (^)(CTLineRef, CFRange *, CFDictionaryRef));
typedef CTRunRef (*ct_token_callback)(CTLineRef, CFIndex, CFIndex, CFDictionaryRef, void *);
CTLineRef CTLineCreateTruncatedLineWithTokenCallback(CTLineRef line, double width, CTLineTruncationType type,
                                                     ct_token_callback callback, void *info)
{
    if (!callback) {
        if (!line) return NULL;
        CFAttributedStringRef dots = CFAttributedStringCreate(NULL, CFSTR("\u2026"), attrs_at(line, line->range.location));
        CTLineRef token = CTLineCreateWithAttributedString(dots), out = CTLineCreateTruncatedLine(line, width, type, token);
        CFRelease(token);
        CFRelease(dots);
        return out;
    }
    return truncated_asking(line, width, type, ^CTRunRef(CTLineRef l, CFRange *r, CFDictionaryRef a) {
        return callback(l, r->location, r->length, a, info);
    });
}

CTLineRef CTLineCreateTruncatedLineWithTokenHandler(CTLineRef line, double width, CTLineTruncationType type,
                                                    CTRunRef (^handler)(CTLineRef, CFRange *, CFDictionaryRef))
{
    if (!handler) return CTLineCreateTruncatedLineWithTokenCallback(line, width, type, NULL, NULL);
    return truncated_asking(line, width, type, handler);
}

/* A line that ends inside a word keeps the paragraph's shaping there (Apple cuts the glyphs of the typesetter's
 * run: the last letter stays kerned with the one after the break).  Left-to-right text only. */
CTLineRef ct_line_broken(CFAttributedStringRef str, CFRange r)
{
    CFStringRef s = CFAttributedStringGetString(str);
    CFIndex length = CFStringGetLength(s), hi = r.location + r.length;
    CFCharacterSetRef ws = CFCharacterSetGetPredefined(kCFCharacterSetWhitespaceAndNewline);
    if (r.length <= 0 || hi >= length || CFCharacterSetIsCharacterMember(ws, CFStringGetCharacterAtIndex(s, hi - 1))
        || CFCharacterSetIsCharacterMember(ws, CFStringGetCharacterAtIndex(s, hi)))
        return ct_line_make(str, r);
    /* the text up to the end of the word after the break is enough context */
    CFIndex end = hi;
    while (end < length && !CFCharacterSetIsCharacterMember(ws, CFStringGetCharacterAtIndex(s, end))) end++;
    CTLineRef wide = ct_line_make(str, CFRangeMake(r.location, end - r.location));
    int boundary = 0, plain = !wide->rtl;
    for (CFIndex i = 0; i < CFArrayGetCount(wide->runs); i++) {
        CTRunRef run = CFArrayGetValueAtIndex(wide->runs, i);
        if (run->status & (kCTRunStatusRightToLeft | kCTRunStatusNonMonotonic)) plain = 0;
        for (CFIndex k = 0; k < run->count; k++) if (run->indices[k] == hi) boundary = 1;
    }
    if (!plain || !boundary) { CFRelease(wide); return ct_line_make(str, r); }
    struct __CTLine *l = ct_new(CT_LINE, sizeof *l);
    l->string = CFRetain(str);
    l->runs = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    l->range = r;
    double x = 0;
    for (CFIndex i = 0; i < CFArrayGetCount(wide->runs); i++) take(l, slice(CFArrayGetValueAtIndex(wide->runs, i), r.location, hi, &x));
    l->width = x;
    CFRelease(wide);
    return l;
}

/* What a glyph is to justification: a space, the end of a letter that may open, or neither.  A cluster opens after its
 * last glyph, and only when what follows it is not a space (a tab is not one). */
enum { J_NONE, J_SPACE, J_SPACES, J_LETTER, J_LIGATURE };
static int is_stretch_space(UniChar c) { return c == ' ' || c == 0xa0; }
static int justify_kind(CFStringRef s, CTRunRef run, CFIndex k, CFIndex start, CFIndex end)
{
    CFIndex at = run->indices[k], next = end, prev = run->range.location - 1;
    if (at >= end) return J_NONE;
    if (is_stretch_space(CFStringGetCharacterAtIndex(s, at))) return at + 1 < end && is_stretch_space(CFStringGetCharacterAtIndex(s, at + 1)) ? J_SPACES : J_SPACE;
    int back = (run->status & kCTRunStatusRightToLeft) != 0;
    if (back ? k > 0 && run->indices[k - 1] == at : k + 1 < run->count && run->indices[k + 1] == at) return J_NONE;
    for (CFIndex i = 0; i < run->count; i++) {
        CFIndex x = run->indices[i];
        if (x > at && x < next) next = x;
        if (x < at && x > prev) prev = x;
    }
    if (next == end && run->range.location + run->range.length < end) next = run->range.location + run->range.length;
    CFRange c = CFStringGetRangeOfComposedCharactersAtIndex(s, at);
    if (back) {
        /* right to left the letter opens towards what stands to its right, the character before it */
        if (prev < start || is_stretch_space(CFStringGetCharacterAtIndex(s, prev))) return J_NONE;
    } else if (next >= end || next < c.location + c.length || is_stretch_space(CFStringGetCharacterAtIndex(s, next))) {
        return J_NONE;
    }
    return next > c.location + c.length ? J_LIGATURE : J_LETTER;
}

/* Measured on macOS 26.7.2: spaces take the extra width first, half an em each (a space before another space, a whole
 * em); what is left opens the letters as well, a space growing by half an em and half a letter's share.  A letter grows
 * by at most 37/128 em.  Shrinking is the same with -11/256 em per space and at most 11/128 em per letter.  A ligature
 * opens like one letter and reports half of that in its advance.  Only what follows the last tab moves. */
CTLineRef CTLineCreateJustifiedLine(CTLineRef line, CGFloat justificationFactor, double justificationWidth)
{
    if (!line) return NULL;
    CTLineRef r = ct_line_make(line->string, line->range);
    struct __CTLine *l = (struct __CTLine *)r;
    CFStringRef s = CFAttributedStringGetString(l->string);
    CFIndex start = l->range.location, end = start + l->range.length;
    while (end > start && CFCharacterSetIsCharacterMember(CFCharacterSetGetPredefined(kCFCharacterSetWhitespaceAndNewline), CFStringGetCharacterAtIndex(s, end - 1))) end--;
    for (CFIndex i = end; i > start; i--) if (CFStringGetCharacterAtIndex(s, i - 1) == '\t') { start = i; break; }
    double singles = 0, doubles = 0, letters = 0;
    for (CFIndex i = 0; i < CFArrayGetCount(l->runs); i++) {
        CTRunRef run = CFArrayGetValueAtIndex(l->runs, i);
        for (CFIndex k = 0; k < run->count; k++) {
            if (run->indices[k] < start) continue;
            int kind = justify_kind(s, run, k, start, end);
            singles += kind == J_SPACE;
            doubles += kind == J_SPACES;
            letters += kind >= J_LETTER;
        }
    }
    double extra = (justificationWidth - (l->width - l->trailing)) * justificationFactor;
    CTFontRef font = CFArrayGetCount(l->runs) ? ((CTRunRef)CFArrayGetValueAtIndex(l->runs, 0))->font : NULL;
    double size = font ? font->size : 0, per = size * (extra > 0 ? 0.5 : -11.0 / 256), most = size * (extra > 0 ? 37.0 / 128 : 11.0 / 128);
    double units = singles + 2 * doubles, y = 0, one = 0, two = 0;
    if (!units) y = letters ? extra / letters : 0;
    else if (letters && fabs(extra) > fabs(units * per)) {
        y = (extra - units * per) / (letters + singles / 2);
        if (fabs(y) > most) y = copysign(most, y);
    }
    if (units) {
        double share = singles * (per + y / 2) + doubles * 2 * per, k = share ? (extra - y * letters) / share : 0;
        one = y ? (per + y / 2) * k : extra / units;
        two = y ? 2 * per * k : 2 * extra / units;
    }
    double shift = 0;
    for (CFIndex i = 0; i < CFArrayGetCount(l->runs); i++) {
        struct __CTRun *run = (struct __CTRun *)CFArrayGetValueAtIndex(l->runs, i);
        double *add = calloc(run->count + 1, sizeof *add), *told = calloc(run->count + 1, sizeof *told);
        for (CFIndex k = 0; k < run->count; k++) {
            if (run->indices[k] >= end) add[k] = told[k] = -run->advances[k].width;   /* trailing white space hangs no more */
            else if (run->indices[k] >= start) {
                int kind = justify_kind(s, run, k, start, end);
                add[k] = kind == J_SPACE ? one : kind == J_SPACES ? two : kind >= J_LETTER ? y : 0;
                told[k] = kind == J_LIGATURE ? y / 2 : add[k];
            }
        }
        for (CFIndex k = 0; k < run->count; k++) {
            run->positions[k].x += shift;
            run->advances[k].width += told[k];
            run->opened += add[k] - told[k];
            shift += add[k];
        }
        free(add);
        free(told);
    }
    l->width += shift;
    l->trailing = 0;
    return r;
}

/* ---- run accessors ---- */
CFIndex CTRunGetGlyphCount(CTRunRef r) { return r ? r->count : 0; }
CFDictionaryRef CTRunGetAttributes(CTRunRef r) { return r ? r->attrs : NULL; }
CTRunStatus CTRunGetStatus(CTRunRef r) { return r ? r->status : kCTRunStatusNoStatus; }
CFRange CTRunGetStringRange(CTRunRef r) { return r ? r->range : CFRangeMake(0, 0); }
CGAffineTransform CTRunGetTextMatrix(CTRunRef r) { return r ? r->text_matrix : CGAffineTransformIdentity; }
const CGGlyph *CTRunGetGlyphsPtr(CTRunRef r) { return r ? r->glyphs : NULL; }
const CGPoint *CTRunGetPositionsPtr(CTRunRef r) { return r ? r->positions : NULL; }
const CGSize *CTRunGetAdvancesPtr(CTRunRef r) { return r ? r->advances : NULL; }
const CFIndex *CTRunGetStringIndicesPtr(CTRunRef r) { return r ? r->indices : NULL; }

static CFIndex clip(CTRunRef r, CFRange *range)
{
    if (!r || range->location < 0 || range->location >= r->count) return 0;
    CFIndex n = range->length ? range->length : r->count - range->location;
    return range->location + n > r->count ? r->count - range->location : n;
}
void CTRunGetGlyphs(CTRunRef r, CFRange range, CGGlyph *buffer) { CFIndex n = clip(r, &range); if (n) memcpy(buffer, r->glyphs + range.location, n * sizeof *buffer); }
void CTRunGetPositions(CTRunRef r, CFRange range, CGPoint *buffer) { CFIndex n = clip(r, &range); if (n) memcpy(buffer, r->positions + range.location, n * sizeof *buffer); }
void CTRunGetAdvances(CTRunRef r, CFRange range, CGSize *buffer) { CFIndex n = clip(r, &range); if (n) memcpy(buffer, r->advances + range.location, n * sizeof *buffer); }
void CTRunGetStringIndices(CTRunRef r, CFRange range, CFIndex *buffer) { CFIndex n = clip(r, &range); if (n) memcpy(buffer, r->indices + range.location, n * sizeof *buffer); }

double CTRunGetTypographicBounds(CTRunRef r, CFRange range, CGFloat *ascent, CGFloat *descent, CGFloat *leading)
{
    if (ascent) *ascent = r ? r->font->ascent : 0;
    if (descent) *descent = r ? r->font->descent : 0;
    if (leading) *leading = r ? r->font->leading : 0;
    CFIndex n = clip(r, &range);
    double w = 0;
    for (CFIndex i = 0; i < n; i++) w += r->advances[range.location + i].width;
    if (n && n == r->count) w += r->opened;
    return w;
}

CGRect CTRunGetImageBounds(CTRunRef r, CGContextRef context, CFRange range)
{
    if (!r) return CGRectNull;
    CGRect b = run_image_bounds(r, range);
    if (context && !CGRectIsNull(b)) { CGPoint p = CGContextGetTextPosition(context); b = CGRectOffset(b, p.x, p.y); }
    return b;
}

void CTRunDraw(CTRunRef r, CGContextRef context, CFRange range)
{
    CFIndex n = clip(r, &range);
    if (!n || !context) return;
    CGPoint at = CGContextGetTextPosition(context);
    CGPoint *p = malloc(n * sizeof *p);
    for (CFIndex i = 0; i < n; i++) p[i] = r->positions[range.location + i];
    CGContextSaveGState(context);
    CGColorRef c = (CGColorRef)CFDictionaryGetValue(r->attrs, kCTForegroundColorAttributeName);
    CFBooleanRef from = CFDictionaryGetValue(r->attrs, kCTForegroundColorFromContextAttributeName);
    if (c && CFGetTypeID(c) == CGColorGetTypeID()) CGContextSetFillColorWithColor(context, c);
    else if (!from || !CFBooleanGetValue(from)) CGContextSetGrayFillColor(context, 0, 1);
    ct_font_draw(r->font, r->glyphs + range.location, p, n, context);
    if (number(r->attrs, kCTUnderlineStyleAttributeName, 0) != 0) {
        CGColorRef u = (CGColorRef)CFDictionaryGetValue(r->attrs, kCTUnderlineColorAttributeName);
        if (u) CGContextSetFillColorWithColor(context, u);
        double w = 0;
        for (CFIndex i = 0; i < n; i++) w += r->advances[range.location + i].width;
        CGContextFillRect(context, CGRectMake(at.x + p[0].x, at.y + r->font->uline_pos - r->font->uline_thick / 2, w, r->font->uline_thick));
    }
    CGContextRestoreGState(context);
    free(p);
}

CTLineRef CTLineCreateWithString(CFStringRef string, CTFontRef font, CFDictionaryRef attributes)
{
    if (!string) return NULL;
    CFMutableDictionaryRef d = attributes ? CFDictionaryCreateMutableCopy(NULL, 0, attributes)
                                          : CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (font) CFDictionarySetValue(d, kCTFontAttributeName, font);
    CFAttributedStringRef a = CFAttributedStringCreate(NULL, string, d);
    CTLineRef l = CTLineCreateWithAttributedString(a);
    CFRelease(a);
    CFRelease(d);
    return l;
}
bool CTLineIsRightToLeft(CTLineRef line) { return line && line->rtl; }
CGRect CTLineGetDefaultBounds(CTLineRef line) { return CTLineGetBoundsWithOptions(line, 0); }
CTFontRef CTRunGetFont(CTRunRef run) { return run ? run->font : NULL; }
