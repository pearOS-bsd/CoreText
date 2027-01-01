/* CoreText of pearOS: internal declarations.  BSD-2-Clause. */
#ifndef CT_INT_H
#define CT_INT_H
#include <CoreText/CoreText.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <hb.h>
#include <hb-ot.h>

/* CFRuntime.h is not in the public SDK: the SPI is declared here with its real layout (LP64) */
typedef struct { uintptr_t _cfisa; uint8_t _cfinfo[4]; uint32_t _rc; } ct_cfbase;

enum { CT_FONT, CT_DESC, CT_COLLECTION, CT_PSTYLE, CT_LINE, CT_RUN, CT_TYPESETTER, CT_FRAMESETTER, CT_FRAME, CT_RUNDELEGATE, CT_TEXTTAB, CT_GLYPHINFO, CT_CLASSES };
void *ct_new(int cls, size_t size);
CFTypeID ct_typeid(int cls);
/* finalizers, one per class, defined by the file that owns the class */
void ct_font_fin(void *), ct_desc_fin(void *), ct_collection_fin(void *), ct_pstyle_fin(void *), ct_line_fin(void *), ct_run_fin(void *),
     ct_typesetter_fin(void *), ct_framesetter_fin(void *), ct_frame_fin(void *), ct_rundelegate_fin(void *), ct_texttab_fin(void *), ct_glyphinfo_fin(void *);
Boolean ct_font_equal(CFTypeRef, CFTypeRef), ct_desc_equal(CFTypeRef, CFTypeRef), ct_pstyle_equal(CFTypeRef, CFTypeRef);
CFHashCode ct_font_hash(CFTypeRef);

/* positions are kept in font units times this, so that variable fonts keep fractional advances */
#define CT_UNIT 64

/* one face of one font file (or a named instance of a variable font); never freed */
typedef struct ct_face {
    struct ct_face *next;
    char *path;                 /* NULL for fonts made from data */
    unsigned index;             /* face in a collection */
    int instance;               /* named instance of a variable font, -1: none */
    hb_face_t *face;
    CFStringRef ps, family, style, full;
    int weight, italic, bold, mono, width_class, family_class, color;
} ct_face;

ct_face *ct_face_by_name(CFStringRef name);                    /* PostScript, full or family name; NULL: unknown */
ct_face *ct_face_by_family(CFStringRef family, int weight, int italic);
CFArrayRef ct_faces_of_file(const char *path);                  /* of ct_face pointers */
CFArrayRef ct_faces_of_data(CFDataRef data);
CFArrayRef ct_faces_all(void);
int ct_face_register_file(const char *path);
int ct_face_unregister_file(const char *path);
CFStringRef ct_face_name(const ct_face *f, hb_ot_name_id_t id);
int ct_face_has(const ct_face *f, hb_codepoint_t c);

/* a glyph that replaces the text `string` where an attributed string carries it */
struct __CTGlyphInfo { ct_cfbase base; CGGlyph glyph; CFStringRef string; };

struct __CTFontDescriptor {
    ct_cfbase base;
    CFDictionaryRef attrs;      /* what was asked for */
    ct_face *face;              /* resolved, may be NULL */
    CFTypeRef client;           /* CTFontDescriptorSetClientObject */
};
CTFontDescriptorRef ct_desc_new(CFDictionaryRef attrs, ct_face *face);
ct_face *ct_desc_resolve(CTFontDescriptorRef d);
/* the variable-font settings and features asked for in attributes */
void ct_features_from_attributes(CFDictionaryRef attrs, hb_feature_t *f, unsigned *n, unsigned max);

struct __CTFont {
    ct_cfbase base;
    ct_face *face;
    CGFloat size;
    CGAffineTransform matrix;
    CFDictionaryRef attrs;      /* of the descriptor it was made from */
    CFTypeRef client;           /* CTFontSetClientObject */
    hb_font_t *hb;              /* scale: units per em * CT_UNIT */
    unsigned upem;
    double scale;               /* points per hb unit */
    double ascent, descent, leading, cap, xheight, uline_pos, uline_thick, slant;
    CGRect bbox;
    int ui_type;                /* -1: not made for a UI type */
};
CTFontRef ct_font_new(ct_face *face, CGFloat size, const CGAffineTransform *m, CFDictionaryRef attrs);
CTFontRef ct_font_default(void);
void ct_text_style_metrics(struct __CTFont *f);
CTFontRef ct_font_fallback(CTFontRef font, hb_codepoint_t c);   /* retained; NULL when no font has it */
double ct_font_advance(CTFontRef font, CGGlyph g);
hb_font_t *ct_variation_font(hb_font_t *font);      /* takes the reference */
void ct_font_draw(CTFontRef font, const CGGlyph *glyphs, const CGPoint *positions, size_t count, CGContextRef ctx);
CGFloat ct_font_image_scale(CTFontRef f, CGPoint *origin);
int ct_font_advance_units(CTFontRef f, CGGlyph g, int units);
int ct_font_draw_color(CTFontRef f, CGGlyph g, CGPoint at, CGFloat scale, CGContextRef c);

/* paragraph settings */
typedef struct {
    CTTextAlignment alignment;
    CTLineBreakMode break_mode;
    CTWritingDirection direction;
    CGFloat first_indent, head_indent, tail_indent, tab_interval, line_height_multiple, max_height, min_height,
            line_spacing, paragraph_spacing, paragraph_spacing_before, max_spacing, min_spacing, spacing_adjust;
    CTLineBoundsOptions bounds_options;
    CFArrayRef tabs;
} ct_para;
struct __CTParagraphStyle { ct_cfbase base; ct_para p; };
void ct_para_of(CFAttributedStringRef s, CFIndex at, ct_para *out);

struct __CTRun {
    ct_cfbase base;
    CTFontRef font;
    CFDictionaryRef attrs;
    CFRange range;              /* in the string */
    CFIndex count;
    CGGlyph *glyphs;
    CGPoint *positions;         /* relative to the line's origin */
    CGSize *advances;
    CFIndex *indices;
    double opened;              /* width justification gave its ligatures beyond their reported advances */
    double *kern;               /* advance minus the glyph's own advance */
    double *shift;              /* how far shaping moved the glyph from the pen */
    CTRunStatus status;
    CGAffineTransform text_matrix;
};

struct __CTLine {
    ct_cfbase base;
    CFAttributedStringRef string;
    CFMutableArrayRef runs;     /* in visual order */
    CFRange range;
    double ascent, descent, leading, width, trailing, pen;
    int rtl;                    /* paragraph direction */
    CFIndex glyph_count;
};
CTLineRef ct_line_make(CFAttributedStringRef s, CFRange r);
CTLineRef ct_line_broken(CFAttributedStringRef s, CFRange r);   /* a line of a typesetter */

struct __CTTypesetter {
    ct_cfbase base;
    CFAttributedStringRef string;
    CFIndex length;
    double *widths;             /* advance of each UTF-16 unit, made on first use */
};
#endif
