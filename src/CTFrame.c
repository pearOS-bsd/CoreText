/* CTTypesetter, CTFramesetter, CTFrame, CTTextTab: line breaking (ICU) and stacking lines in a rectangle.
 * BSD-2-Clause. */
#include "ct_int.h"
#include "ct_icu.h"

/* ---- typesetter ---- */
CFTypeID CTTypesetterGetTypeID(void) { return ct_typeid(CT_TYPESETTER); }
void ct_typesetter_fin(void *o) { struct __CTTypesetter *t = o; CFRelease(t->string); free(t->widths); }
CTTypesetterRef CTTypesetterCreateWithAttributedString(CFAttributedStringRef string)
{
    if (!string) return NULL;
    struct __CTTypesetter *t = ct_new(CT_TYPESETTER, sizeof *t);
    t->string = CFRetain(string);
    t->length = CFAttributedStringGetLength(string);
    return t;
}
CTTypesetterRef CTTypesetterCreateWithAttributedStringAndOptions(CFAttributedStringRef string, CFDictionaryRef options)
{
    return CTTypesetterCreateWithAttributedString(string);
}

static int is_break_char(UniChar c) { return c == '\n' || c == '\r' || c == 0x2028 || c == 0x2029 || c == 0x85; }

/* the advance of every unit, from the shaping of each paragraph (the whole cluster's on its first unit) */
static void measure(struct __CTTypesetter *t)
{
    if (t->widths) return;
    t->widths = calloc(t->length + 1, sizeof *t->widths);
    CFStringRef s = CFAttributedStringGetString(t->string);
    for (CFIndex at = 0; at < t->length;) {
        CFIndex end = at;
        while (end < t->length && !is_break_char(CFStringGetCharacterAtIndex(s, end))) end++;
        if (end < t->length) end++;
        CTLineRef l = ct_line_make(t->string, CFRangeMake(at, end - at));
        for (CFIndex i = 0; i < CFArrayGetCount(l->runs); i++) {
            CTRunRef r = CFArrayGetValueAtIndex(l->runs, i);
            for (CFIndex k = 0; k < r->count; k++) t->widths[r->indices[k]] += r->advances[k].width;
        }
        CFRelease(l);
        at = end;
    }
}

/* how many units fit in `width` from `start`; by_cluster: break anywhere */
static CFIndex suggest(struct __CTTypesetter *t, CFIndex start, double width, int by_cluster)
{
    if (!t || start < 0 || start >= t->length) return 0;
    measure(t);
    CFStringRef s = CFAttributedStringGetString(t->string);
    CFIndex para = start;
    while (para < t->length && !is_break_char(CFStringGetCharacterAtIndex(s, para))) para++;
    CFIndex para_end = para;
    if (para_end < t->length) {
        if (CFStringGetCharacterAtIndex(s, para_end) == '\r' && para_end + 1 < t->length && CFStringGetCharacterAtIndex(s, para_end + 1) == '\n') para_end++;
        para_end++;
    }
    CFCharacterSetRef ws = CFCharacterSetGetPredefined(kCFCharacterSetWhitespaceAndNewline);
    double w = 0;
    CFIndex i = start;
    for (; i < para_end; i++) {
        w += t->widths[i];
        /* white space may hang past the margin */
        if (w > width + 1e-6 && (by_cluster || !CFCharacterSetIsCharacterMember(ws, CFStringGetCharacterAtIndex(s, i)))) break;
    }
    if (i >= para_end) return para_end - start;
    /* unit i does not fit */
    CFIndex n = para_end - start;
    UniChar *text = malloc(n * sizeof *text);
    CFStringGetCharacters(s, CFRangeMake(start, n), text);
    int status = 0;
    CFIndex at = 0;
    if (!by_cluster) {
        UBreakIterator *b = ubrk_open(CT_UBRK_LINE, "en", text, (int32_t)n, &status);
        if (status <= 0) {
            CFIndex lim = i - start;
            at = ubrk_isBoundary(b, (int32_t)lim) ? lim : ubrk_preceding(b, (int32_t)lim);
            ubrk_close(b);
        }
    }
    if (at <= 0) {
        CFRange c = CFStringGetRangeOfComposedCharactersAtIndex(s, i);
        at = c.location - start;
        if (at <= 0) at = c.location + c.length - start;
    }
    free(text);
    return at;
}

CFIndex CTTypesetterSuggestLineBreakWithOffset(CTTypesetterRef t, CFIndex startIndex, double width, double offset)
{
    return suggest((struct __CTTypesetter *)t, startIndex, width, 0);
}
CFIndex CTTypesetterSuggestLineBreak(CTTypesetterRef t, CFIndex startIndex, double width) { return suggest((struct __CTTypesetter *)t, startIndex, width, 0); }
CFIndex CTTypesetterSuggestClusterBreakWithOffset(CTTypesetterRef t, CFIndex startIndex, double width, double offset)
{
    return suggest((struct __CTTypesetter *)t, startIndex, width, 1);
}
CFIndex CTTypesetterSuggestClusterBreak(CTTypesetterRef t, CFIndex startIndex, double width) { return suggest((struct __CTTypesetter *)t, startIndex, width, 1); }
CTLineRef CTTypesetterCreateLineWithOffset(CTTypesetterRef t, CFRange stringRange, double offset)
{
    if (!t) return NULL;
    CFIndex length = ((const struct __CTTypesetter *)t)->length;
    if (stringRange.length <= 0) stringRange.length = length - stringRange.location;
    return ct_line_broken(t->string, stringRange);
}
CTLineRef CTTypesetterCreateLine(CTTypesetterRef t, CFRange stringRange) { return CTTypesetterCreateLineWithOffset(t, stringRange, 0); }

/* ---- frames ---- */
struct __CTFramesetter { ct_cfbase base; CTTypesetterRef typesetter; };
struct __CTFrame {
    ct_cfbase base;
    CGPathRef path;
    CFDictionaryRef attrs;
    CFMutableArrayRef lines;
    CGPoint *origins;
    CFRange range, visible;
};
CFTypeID CTFramesetterGetTypeID(void) { return ct_typeid(CT_FRAMESETTER); }
CFTypeID CTFrameGetTypeID(void) { return ct_typeid(CT_FRAME); }
void ct_framesetter_fin(void *o) { CFRelease(((struct __CTFramesetter *)o)->typesetter); }
void ct_frame_fin(void *o)
{
    struct __CTFrame *f = o;
    CGPathRelease(f->path);
    if (f->attrs) CFRelease(f->attrs);
    CFRelease(f->lines);
    free(f->origins);
}

CTFramesetterRef CTFramesetterCreateWithAttributedString(CFAttributedStringRef attrString)
{
    if (!attrString) return NULL;
    struct __CTFramesetter *f = ct_new(CT_FRAMESETTER, sizeof *f);
    f->typesetter = CTTypesetterCreateWithAttributedString(attrString);
    return f;
}
CTFramesetterRef CTFramesetterCreateWithTypesetter(CTTypesetterRef typesetter)
{
    if (!typesetter) return NULL;
    struct __CTFramesetter *f = ct_new(CT_FRAMESETTER, sizeof *f);
    f->typesetter = (CTTypesetterRef)CFRetain(typesetter);
    return f;
}
CTTypesetterRef CTFramesetterGetTypesetter(CTFramesetterRef f) { return f ? f->typesetter : NULL; }

typedef struct { CTLineRef line; double x, y; } placed;

/* lay lines from `start` into width x height; returns the number of lines, *used = their height and widest extent */
static CFIndex layout(CTTypesetterRef ts, CFRange range, double width, double height, placed **out, CGSize *used, CFIndex *fit)
{
    CFAttributedStringRef str = ts->string;
    CFStringRef s = CFAttributedStringGetString(str);
    CFIndex at = range.location, end = range.length ? range.location + range.length : ts->length, n = 0, cap = 0;
    double y = 0, widest = 0, carry = 0;
    placed *p = NULL;
    while (at < end) {
        ct_para para;
        ct_para_of(str, at, &para);
        int first = at == 0 || is_break_char(CFStringGetCharacterAtIndex(s, at - 1));
        double indent = first ? para.first_indent : para.head_indent;
        double right = para.tail_indent > 0 ? para.tail_indent : width + para.tail_indent;
        double room = right - indent;
        if (room < 0) break;
        CFIndex len;
        CTLineRef line = NULL;
        if (para.break_mode == kCTLineBreakByWordWrapping || para.break_mode == kCTLineBreakByCharWrapping) {
            len = suggest((struct __CTTypesetter *)ts, at, room, para.break_mode == kCTLineBreakByCharWrapping);
            if (at + len > end) len = end - at;
            if (len <= 0) break;
            line = ct_line_broken(str, CFRangeMake(at, len));
        } else {
            CFIndex e = at;
            while (e < end && !is_break_char(CFStringGetCharacterAtIndex(s, e))) e++;
            if (e < end) e++;
            len = e - at;
            line = ct_line_make(str, CFRangeMake(at, len));
            /* measured: Apple's framesetter keeps the whole paragraph when clipping and cuts it when truncating */
            if (para.break_mode >= kCTLineBreakByTruncatingHead && line->width - line->trailing > room) {
                CFDictionaryRef a = CFAttributedStringGetAttributes(str, at, NULL);
                CFAttributedStringRef es = CFAttributedStringCreate(NULL, CFSTR("\u2026"), a);
                CTLineRef tok = CTLineCreateWithAttributedString(es);
                CTLineRef cut = CTLineCreateTruncatedLine(line, room, para.break_mode == kCTLineBreakByTruncatingHead ? kCTLineTruncationStart
                                : para.break_mode == kCTLineBreakByTruncatingMiddle ? kCTLineTruncationMiddle : kCTLineTruncationEnd, tok);
                CFRelease(tok);
                CFRelease(es);
                if (cut) { CFRelease(line); line = cut; }
            }
        }
        double asc = floor(line->ascent + 0.5), desc = floor(line->descent + 0.5), lead = floor(line->leading + 0.5), h = asc + desc;
        if (para.line_height_multiple > 0) h *= para.line_height_multiple;
        if (para.min_height > 0 && h < para.min_height) h = para.min_height;
        if (para.max_height > 0 && h > para.max_height) h = para.max_height;
        double top = y + carry + (first && n ? para.paragraph_spacing_before : 0);
        double baseline = top + (h - desc);
        if (baseline + desc > height + 1e-6) { CFRelease(line); break; }
        int last = at + len >= end || is_break_char(CFStringGetCharacterAtIndex(s, at + len - 1));
        if (para.alignment == kCTTextAlignmentJustified && !last) {
            CTLineRef j = CTLineCreateJustifiedLine(line, 1, room);
            if (j) { CFRelease(line); line = j; }
        }
        double flush = 0;
        CTTextAlignment al = para.alignment;
        if (al == kCTTextAlignmentRight) flush = 1;
        else if (al == kCTTextAlignmentCenter) flush = 0.5;
        else if ((al == kCTTextAlignmentNatural || al == kCTTextAlignmentJustified) && line->rtl) flush = 1;
        double x = indent + (width < 1e6 ? CTLineGetPenOffsetForFlush(line, flush, room) : 0);
        if (n == cap) { cap = cap ? cap * 2 : 16; p = realloc(p, cap * sizeof *p); }
        p[n].line = line;
        p[n].x = x;
        p[n].y = baseline;
        n++;
        double w = indent + line->width - line->trailing + (para.tail_indent < 0 ? -para.tail_indent : 0);
        if (w > widest) widest = w;
        y = baseline + desc;
        double spacing = para.line_spacing + para.spacing_adjust;
        if (para.min_spacing > spacing) spacing = para.min_spacing;
        carry = lead + spacing + (last ? para.paragraph_spacing : 0);
        at += len;
    }
    if (used) *used = CGSizeMake(widest, y);
    if (fit) *fit = at - range.location;
    *out = p;
    return n;
}

CTFrameRef CTFramesetterCreateFrame(CTFramesetterRef fs, CFRange stringRange, CGPathRef path, CFDictionaryRef frameAttributes)
{
    if (!fs || !path) return NULL;
    struct __CTFrame *f = ct_new(CT_FRAME, sizeof *f);
    f->path = CGPathRetain(path);
    f->attrs = frameAttributes ? CFRetain(frameAttributes) : NULL;
    f->lines = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    CGRect box = CGPathGetBoundingBox(path);
    placed *p;
    CFIndex fit, n = layout(fs->typesetter, stringRange, box.size.width, box.size.height, &p, NULL, &fit);
    f->origins = calloc(n + 1, sizeof *f->origins);
    for (CFIndex i = 0; i < n; i++) {
        CFArrayAppendValue(f->lines, p[i].line);
        CFRelease(p[i].line);
        f->origins[i] = CGPointMake(p[i].x, box.size.height - p[i].y);
    }
    free(p);
    f->range = CFRangeMake(stringRange.location, stringRange.length ? stringRange.length : fs->typesetter->length - stringRange.location);
    f->visible = CFRangeMake(stringRange.location, fit);
    return f;
}

CGSize CTFramesetterSuggestFrameSizeWithConstraints(CTFramesetterRef fs, CFRange stringRange, CFDictionaryRef frameAttributes, CGSize constraints, CFRange *fitRange)
{
    if (!fs) return CGSizeZero;
    double w = constraints.width > 0 ? constraints.width : 1e7, h = constraints.height > 0 ? constraints.height : 1e7;
    placed *p;
    CGSize used;
    CFIndex fit, n = layout(fs->typesetter, stringRange, w, h, &p, &used, &fit);
    for (CFIndex i = 0; i < n; i++) CFRelease(p[i].line);
    free(p);
    if (fitRange) *fitRange = CFRangeMake(stringRange.location, fit);
    return used;
}

CFRange CTFrameGetStringRange(CTFrameRef f) { return f ? f->range : CFRangeMake(0, 0); }
CFRange CTFrameGetVisibleStringRange(CTFrameRef f) { return f ? f->visible : CFRangeMake(0, 0); }
CGPathRef CTFrameGetPath(CTFrameRef f) { return f ? f->path : NULL; }
CFDictionaryRef CTFrameGetFrameAttributes(CTFrameRef f) { return f ? f->attrs : NULL; }
CFArrayRef CTFrameGetLines(CTFrameRef f) { return f ? f->lines : NULL; }
void CTFrameGetLineOrigins(CTFrameRef f, CFRange range, CGPoint origins[])
{
    if (!f) return;
    CFIndex count = CFArrayGetCount(f->lines), n = range.length ? range.length : count - range.location;
    for (CFIndex i = 0; i < n && range.location + i < count; i++) origins[i] = f->origins[range.location + i];
}
void CTFrameDraw(CTFrameRef f, CGContextRef context)
{
    if (!f || !context) return;
    CGRect box = CGPathGetBoundingBox(f->path);
    for (CFIndex i = 0; i < CFArrayGetCount(f->lines); i++) {
        CGContextSetTextPosition(context, box.origin.x + f->origins[i].x, box.origin.y + f->origins[i].y);
        CTLineDraw(CFArrayGetValueAtIndex(f->lines, i), context);
    }
}
