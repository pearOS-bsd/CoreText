/* CTParagraphStyle and CTTextTab.  BSD-2-Clause. */
#include "ct_int.h"

static const ct_para defaults = { .alignment = kCTTextAlignmentNatural, .break_mode = kCTLineBreakByWordWrapping, .direction = kCTWritingDirectionNatural };

CFTypeID CTParagraphStyleGetTypeID(void) { return ct_typeid(CT_PSTYLE); }
void ct_pstyle_fin(void *o) { struct __CTParagraphStyle *s = o; if (s->p.tabs) CFRelease(s->p.tabs); }
Boolean ct_pstyle_equal(CFTypeRef a, CFTypeRef b) { return !memcmp(&((const struct __CTParagraphStyle *)a)->p, &((const struct __CTParagraphStyle *)b)->p, sizeof(ct_para)); }

#define F(spec, field) case spec: *size = sizeof p->field; return &p->field;
static void *field(ct_para *p, CTParagraphStyleSpecifier spec, size_t *size)
{
    switch (spec) {
    F(kCTParagraphStyleSpecifierAlignment, alignment)
    F(kCTParagraphStyleSpecifierFirstLineHeadIndent, first_indent)
    F(kCTParagraphStyleSpecifierHeadIndent, head_indent)
    F(kCTParagraphStyleSpecifierTailIndent, tail_indent)
    F(kCTParagraphStyleSpecifierTabStops, tabs)
    F(kCTParagraphStyleSpecifierDefaultTabInterval, tab_interval)
    F(kCTParagraphStyleSpecifierLineBreakMode, break_mode)
    F(kCTParagraphStyleSpecifierLineHeightMultiple, line_height_multiple)
    F(kCTParagraphStyleSpecifierMaximumLineHeight, max_height)
    F(kCTParagraphStyleSpecifierMinimumLineHeight, min_height)
    F(kCTParagraphStyleSpecifierParagraphSpacing, paragraph_spacing)
    F(kCTParagraphStyleSpecifierParagraphSpacingBefore, paragraph_spacing_before)
    F(kCTParagraphStyleSpecifierBaseWritingDirection, direction)
    F(kCTParagraphStyleSpecifierMaximumLineSpacing, max_spacing)
    F(kCTParagraphStyleSpecifierMinimumLineSpacing, min_spacing)
    F(kCTParagraphStyleSpecifierLineSpacingAdjustment, spacing_adjust)
    F(kCTParagraphStyleSpecifierLineBoundsOptions, bounds_options)
    default:
        break;
    }
    if ((int)spec == 1000) { *size = sizeof p->line_spacing; return &p->line_spacing; }  /* unused */
    return NULL;
}

CTParagraphStyleRef CTParagraphStyleCreate(const CTParagraphStyleSetting *settings, size_t settingCount)
{
    struct __CTParagraphStyle *s = ct_new(CT_PSTYLE, sizeof *s);
    s->p = defaults;
    for (size_t i = 0; i < settingCount; i++) {
        size_t n = 0;
        if ((int)settings[i].spec == 0 || settings[i].value) {
            void *d = field(&s->p, settings[i].spec, &n);
            if (d && settings[i].value && settings[i].valueSize >= n) memcpy(d, settings[i].value, n);
        }
    }
    if (s->p.tabs) CFRetain(s->p.tabs);
    return s;
}
CTParagraphStyleRef CTParagraphStyleCreateCopy(CTParagraphStyleRef style)
{
    if (!style) return NULL;
    struct __CTParagraphStyle *s = ct_new(CT_PSTYLE, sizeof *s);
    s->p = style->p;
    if (s->p.tabs) CFRetain(s->p.tabs);
    return s;
}
bool CTParagraphStyleGetValueForSpecifier(CTParagraphStyleRef style, CTParagraphStyleSpecifier spec, size_t valueBufferSize, void *valueBuffer)
{
    ct_para p = style ? style->p : defaults;
    size_t n = 0;
    void *d = field(&p, spec, &n);
    if (!d || !valueBuffer || valueBufferSize < n) return false;
    memcpy(valueBuffer, d, n);
    return true;
}

void ct_para_of(CFAttributedStringRef s, CFIndex at, ct_para *out)
{
    *out = defaults;
    if (!s || at < 0 || at >= CFAttributedStringGetLength(s)) return;
    CTParagraphStyleRef st = (CTParagraphStyleRef)CFAttributedStringGetAttribute(s, at, kCTParagraphStyleAttributeName, NULL);
    if (st && CFGetTypeID(st) == ct_typeid(CT_PSTYLE)) *out = st->p;
}

/* ---- text tabs ---- */
struct __CTTextTab { ct_cfbase base; CTTextAlignment alignment; double location; CFDictionaryRef options; };
CFTypeID CTTextTabGetTypeID(void) { return ct_typeid(CT_TEXTTAB); }
void ct_texttab_fin(void *o) { struct __CTTextTab *t = o; if (t->options) CFRelease(t->options); }
CTTextTabRef CTTextTabCreate(CTTextAlignment alignment, double location, CFDictionaryRef options)
{
    struct __CTTextTab *t = ct_new(CT_TEXTTAB, sizeof *t);
    t->alignment = alignment;
    t->location = location;
    t->options = options ? CFRetain(options) : NULL;
    return t;
}
CTTextAlignment CTTextTabGetAlignment(CTTextTabRef t) { return t ? t->alignment : kCTTextAlignmentLeft; }
double CTTextTabGetLocation(CTTextTabRef t) { return t ? t->location : 0; }
CFDictionaryRef CTTextTabGetOptions(CTTextTabRef t) { return t ? t->options : NULL; }
