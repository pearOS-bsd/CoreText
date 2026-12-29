/* CoreText of pearOS: colour glyphs (sbix and CBDT images, COLR layers, gradients and composites) drawn with the
 * public CoreGraphics API through HarfBuzz's paint interface.  Coordinates inside the callbacks are the font's
 * (units of hb_font_get_scale).  BSD-2-Clause. */
#include "ct_int.h"

typedef struct { CGContextRef c; CTFontRef font; } paint;
#define FAR 1e7     /* larger than any glyph in font units */

static void push_transform(hb_paint_funcs_t *fs, void *d, float xx, float yx, float xy, float yy, float dx, float dy, void *u)
{
    paint *p = d;
    CGContextSaveGState(p->c);
    CGContextConcatCTM(p->c, CGAffineTransformMake(xx, yx, xy, yy, dx, dy));
}
static void pop_state(hb_paint_funcs_t *fs, void *d, void *u) { CGContextRestoreGState(((paint *)d)->c); }

static void push_clip_glyph(hb_paint_funcs_t *fs, void *d, hb_codepoint_t glyph, hb_font_t *font, void *u)
{
    paint *p = d;
    CGAffineTransform t = CGAffineTransformMakeScale(1 / p->font->scale, 1 / p->font->scale);
    CGPathRef path = CTFontCreatePathForGlyph(p->font, glyph, &t);
    CGContextSaveGState(p->c);
    if (path && !CGPathIsEmpty(path)) {
        CGContextBeginPath(p->c);
        CGContextAddPath(p->c, path);
        CGContextClip(p->c);
    } else
        CGContextClipToRect(p->c, CGRectZero);
    if (path) CGPathRelease(path);
}
static void push_clip_rectangle(hb_paint_funcs_t *fs, void *d, float x0, float y0, float x1, float y1, void *u)
{
    paint *p = d;
    CGContextSaveGState(p->c);
    CGContextClipToRect(p->c, CGRectMake(x0, y0, x1 - x0, y1 - y0));
}

static void color(hb_paint_funcs_t *fs, void *d, hb_bool_t foreground, hb_color_t v, void *u)
{
    paint *p = d;
    CGContextSaveGState(p->c);
    if (!foreground)
        CGContextSetRGBFillColor(p->c, hb_color_get_red(v) / 255.0, hb_color_get_green(v) / 255.0, hb_color_get_blue(v) / 255.0, hb_color_get_alpha(v) / 255.0);
    CGContextFillRect(p->c, CGRectMake(-FAR, -FAR, 2 * FAR, 2 * FAR));
    CGContextRestoreGState(p->c);
}

static hb_bool_t image(hb_paint_funcs_t *fs, void *d, hb_blob_t *blob, unsigned w, unsigned h, hb_tag_t format, float slant,
                       hb_glyph_extents_t *e, void *u)
{
    paint *p = d;
    unsigned n;
    const char *bytes = hb_blob_get_data(blob, &n);
    if (format != HB_PAINT_IMAGE_FORMAT_PNG || !e || !n) return false;
    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)bytes, n);
    CGDataProviderRef pr = CGDataProviderCreateWithCFData(data);
    CGImageRef img = CGImageCreateWithPNGDataProvider(pr, NULL, true, kCGRenderingIntentDefault);
    if (img) {
        CGContextDrawImage(p->c, CGRectMake(e->x_bearing, e->y_bearing + e->height, e->width, -e->height), img);
        CGImageRelease(img);
    }
    CGDataProviderRelease(pr);
    CFRelease(data);
    return img != NULL;
}

/* the colour line as a CGGradient; lo and hi: the offsets of its first and last stop */
static CGGradientRef gradient(hb_color_line_t *line, float *lo, float *hi)
{
    hb_color_stop_t s[64];
    unsigned n = 64;
    hb_color_line_get_color_stops(line, 0, &n, s);
    if (!n) return NULL;
    for (unsigned i = 1; i < n; i++) {
        hb_color_stop_t x = s[i];
        unsigned k = i;
        while (k && s[k - 1].offset > x.offset) { s[k] = s[k - 1]; k--; }
        s[k] = x;
    }
    *lo = s[0].offset;
    *hi = s[n - 1].offset;
    CGFloat at[64], c[64 * 4];
    for (unsigned i = 0; i < n; i++) {
        at[i] = *hi > *lo ? (s[i].offset - *lo) / (*hi - *lo) : i ? 1 : 0;
        c[4 * i] = hb_color_get_red(s[i].color) / 255.0;
        c[4 * i + 1] = hb_color_get_green(s[i].color) / 255.0;
        c[4 * i + 2] = hb_color_get_blue(s[i].color) / 255.0;
        c[4 * i + 3] = hb_color_get_alpha(s[i].color) / 255.0;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGGradientRef g = CGGradientCreateWithColorComponents(cs, c, at, n);
    CGColorSpaceRelease(cs);
    return g;
}
#define EXTEND (kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation)

static void linear(hb_paint_funcs_t *fs, void *d, hb_color_line_t *line, float x0, float y0, float x1, float y1, float x2, float y2, void *u)
{
    paint *p = d;
    float lo, hi;
    CGGradientRef g = gradient(line, &lo, &hi);
    if (!g) return;
    /* p2 gives the direction of the lines of one colour: the gradient runs across them */
    double px = y2 - y0, py = -(x2 - x0), n = px * px + py * py;
    double k = n ? ((x1 - x0) * px + (y1 - y0) * py) / n : 0;
    double ex = n ? k * px : x1 - x0, ey = n ? k * py : y1 - y0;
    CGContextDrawLinearGradient(p->c, g, CGPointMake(x0 + lo * ex, y0 + lo * ey), CGPointMake(x0 + hi * ex, y0 + hi * ey), EXTEND);
    CGGradientRelease(g);
}
static void radial(hb_paint_funcs_t *fs, void *d, hb_color_line_t *line, float x0, float y0, float r0, float x1, float y1, float r1, void *u)
{
    paint *p = d;
    float lo, hi;
    CGGradientRef g = gradient(line, &lo, &hi);
    if (!g) return;
    CGContextDrawRadialGradient(p->c, g, CGPointMake(x0 + lo * (x1 - x0), y0 + lo * (y1 - y0)), fmax(0, r0 + lo * (r1 - r0)),
                                CGPointMake(x0 + hi * (x1 - x0), y0 + hi * (y1 - y0)), fmax(0, r0 + hi * (r1 - r0)), EXTEND);
    CGGradientRelease(g);
}
/* CoreGraphics has no sweep gradient here: one wedge per degree, the colour interpolated between the stops */
static void sweep(hb_paint_funcs_t *fs, void *d, hb_color_line_t *line, float x, float y, float a0, float a1, void *u)
{
    paint *p = d;
    hb_color_stop_t s[64];
    unsigned n = 64;
    hb_color_line_get_color_stops(line, 0, &n, s);
    if (!n) return;
    CGContextSaveGState(p->c);
    CGContextSetShouldAntialias(p->c, false);
    for (int deg = 0; deg < 360; deg++) {
        double a = (deg + 0.5) * M_PI / 180, t = a1 != a0 ? (a - a0) / (a1 - a0) : 0;
        unsigned below = 0, above = 0;
        for (unsigned i = 0; i < n; i++) {
            if (s[i].offset <= t && (s[below].offset > t || s[i].offset >= s[below].offset)) below = i;
            if (s[i].offset >= t && (s[above].offset < t || s[i].offset <= s[above].offset)) above = i;
        }
        if (s[below].offset > t) below = above;
        if (s[above].offset < t) above = below;
        double w = s[above].offset != s[below].offset ? (t - s[below].offset) / (s[above].offset - s[below].offset) : 0;
#define MIX(f) ((f(s[below].color) * (1 - w) + f(s[above].color) * w) / 255.0)
        CGContextSetRGBFillColor(p->c, MIX(hb_color_get_red), MIX(hb_color_get_green), MIX(hb_color_get_blue), MIX(hb_color_get_alpha));
        CGContextBeginPath(p->c);
        CGContextMoveToPoint(p->c, x, y);
        CGContextAddLineToPoint(p->c, x + FAR * cos(deg * M_PI / 180), y + FAR * sin(deg * M_PI / 180));
        CGContextAddLineToPoint(p->c, x + FAR * cos((deg + 1) * M_PI / 180), y + FAR * sin((deg + 1) * M_PI / 180));
        CGContextFillPath(p->c);
    }
    CGContextRestoreGState(p->c);
}

static CGBlendMode blend(hb_paint_composite_mode_t m)
{
    static const CGBlendMode t[] = {
        kCGBlendModeClear, kCGBlendModeCopy, kCGBlendModeDestinationOver /* dest: nothing to add */, kCGBlendModeNormal,
        kCGBlendModeDestinationOver, kCGBlendModeSourceIn, kCGBlendModeDestinationIn, kCGBlendModeSourceOut,
        kCGBlendModeDestinationOut, kCGBlendModeSourceAtop, kCGBlendModeDestinationAtop, kCGBlendModeXOR,
        kCGBlendModePlusLighter, kCGBlendModeScreen, kCGBlendModeOverlay, kCGBlendModeDarken, kCGBlendModeLighten,
        kCGBlendModeColorDodge, kCGBlendModeColorBurn, kCGBlendModeHardLight, kCGBlendModeSoftLight, kCGBlendModeDifference,
        kCGBlendModeExclusion, kCGBlendModeMultiply, kCGBlendModeHue, kCGBlendModeSaturation, kCGBlendModeColor, kCGBlendModeLuminosity,
    };
    return (unsigned)m < sizeof t / sizeof t[0] ? t[m] : kCGBlendModeNormal;
}
static void push_group_for(hb_paint_funcs_t *fs, void *d, hb_paint_composite_mode_t mode, void *u)
{
    paint *p = d;
    CGContextSaveGState(p->c);
    CGContextSetBlendMode(p->c, blend(mode));
    CGContextBeginTransparencyLayer(p->c, NULL);
}
static void pop_group(hb_paint_funcs_t *fs, void *d, hb_paint_composite_mode_t mode, void *u)
{
    paint *p = d;
    CGContextEndTransparencyLayer(p->c);
    CGContextRestoreGState(p->c);
}

static hb_paint_funcs_t *funcs;
static pthread_once_t once = PTHREAD_ONCE_INIT;
static void make(void)
{
    funcs = hb_paint_funcs_create();
    hb_paint_funcs_set_push_transform_func(funcs, push_transform, NULL, NULL);
    hb_paint_funcs_set_pop_transform_func(funcs, pop_state, NULL, NULL);
    hb_paint_funcs_set_push_clip_glyph_func(funcs, push_clip_glyph, NULL, NULL);
    hb_paint_funcs_set_push_clip_rectangle_func(funcs, push_clip_rectangle, NULL, NULL);
    hb_paint_funcs_set_pop_clip_func(funcs, pop_state, NULL, NULL);
    hb_paint_funcs_set_color_func(funcs, color, NULL, NULL);
    hb_paint_funcs_set_image_func(funcs, image, NULL, NULL);
    hb_paint_funcs_set_linear_gradient_func(funcs, linear, NULL, NULL);
    hb_paint_funcs_set_radial_gradient_func(funcs, radial, NULL, NULL);
    hb_paint_funcs_set_sweep_gradient_func(funcs, sweep, NULL, NULL);
    hb_paint_funcs_set_push_group_for_func(funcs, push_group_for, NULL, NULL);
    hb_paint_funcs_set_pop_group_func(funcs, pop_group, NULL, NULL);
}

/* draws the glyph at `at` when it has colours; 0: the caller fills its outline */
int ct_font_draw_color(CTFontRef f, CGGlyph g, CGPoint at, CGFloat scale, CGContextRef c)
{
    hb_face_t *face = f->face->face;
    if (!hb_ot_color_glyph_has_paint(face, g) && !hb_ot_color_glyph_get_layers(face, g, 0, NULL, NULL)) {
        if (!hb_ot_color_has_png(face)) return 0;
        hb_blob_t *b = hb_ot_color_glyph_reference_png(f->hb, g);
        unsigned n = hb_blob_get_length(b);
        hb_blob_destroy(b);
        if (!n) return 0;
    }
    pthread_once(&once, make);
    paint p = { c, f };
    CGContextSaveGState(c);
    CGContextTranslateCTM(c, at.x, at.y);
    CGContextConcatCTM(c, f->matrix);
    CGContextScaleCTM(c, f->scale * scale, f->scale * scale);
    hb_font_paint_glyph(f->hb, g, funcs, &p, 0, HB_COLOR(0, 0, 0, 255));
    CGContextRestoreGState(c);
    return 1;
}
