/* CoreText of pearOS: variable fonts with fractional advances.  macOS does not round an HVAR delta to a whole font unit
 * (measured on 26.7.2), HarfBuzz does; so the horizontal advance is made here.
 * BSD-2-Clause. */
#include "ct_int.h"

static unsigned u8(const uint8_t *p) { return p[0]; }
static unsigned u16(const uint8_t *p) { return (unsigned)p[0] << 8 | p[1]; }
static int s16(const uint8_t *p) { return (int16_t)u16(p); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)u16(p) << 16 | u16(p + 2); }

typedef struct {
    hb_blob_t *hvar, *hmtx, *hhea;
    int coords[64];             /* normalized, 2.14 */
    unsigned ncoords;
} var_data;

static void var_free(void *p)
{
    var_data *v = p;
    hb_blob_destroy(v->hvar);
    hb_blob_destroy(v->hmtx);
    hb_blob_destroy(v->hhea);
    free(v);
}

/* the delta of one glyph's advance, 0 for anything that does not fit in the table */
static double advance_delta(const var_data *v, unsigned glyph)
{
    unsigned len;
    const uint8_t *t = (const uint8_t *)hb_blob_get_data(v->hvar, &len), *end = t + len;
    if (len < 20) return 0;
    uint32_t so = u32(t + 4), mo = u32(t + 8), outer = 0, inner = glyph;
    if (mo) {
        const uint8_t *m = t + mo;
        if (m + 6 > end) return 0;
        unsigned format = u8(m), ef = u8(m + 1), size = ((ef >> 4) & 3) + 1, bits = (ef & 15) + 1;
        uint32_t count = format ? u32(m + 2) : u16(m + 2), e = 0;
        const uint8_t *d = m + (format ? 6 : 4);
        if (!count) return 0;
        uint32_t i = glyph < count ? glyph : count - 1;
        d += (size_t)i * size;
        if (d + size > end) return 0;
        for (unsigned k = 0; k < size; k++) e = e << 8 | d[k];
        outer = e >> bits;
        inner = e & ((1u << bits) - 1);
    }
    const uint8_t *s = t + so;
    if (s + 8 > end || outer >= u16(s + 6) || s + 12 + 4 * outer > end) return 0;
    const uint8_t *regions = s + u32(s + 2), *data = s + u32(s + 8 + 4 * outer);
    if (regions + 4 > end || data + 6 > end || inner >= u16(data)) return 0;
    unsigned axes = u16(regions), nregions = u16(regions + 2);
    unsigned words = u16(data + 2), count = u16(data + 4), wide = words & 0x8000 ? 2 : 1;
    words &= 0x7fff;
    const uint8_t *indexes = data + 6;
    size_t row = (size_t)(words * 2 + (count - words)) * wide;
    const uint8_t *d = indexes + 2 * count + row * inner;
    if (words > count || d + row > end) return 0;
    double sum = 0;
    for (unsigned r = 0; r < count; r++) {
        int size = (r < words ? 2 : 1) * wide;
        long delta = size == 4 ? (int32_t)u32(d) : size == 2 ? s16(d) : (int8_t)d[0];
        d += size;
        unsigned region = u16(indexes + 2 * r);
        const uint8_t *a = regions + 4 + (size_t)region * axes * 6;
        if (region >= nregions || a + axes * 6 > end) continue;
        double scalar = 1;
        for (unsigned k = 0; k < axes; k++, a += 6) {
            int lo = s16(a), peak = s16(a + 2), hi = s16(a + 4), c = k < v->ncoords ? v->coords[k] : 0;
            if (!peak || lo > peak || peak > hi || (lo < 0 && hi > 0)) continue;
            if (c == peak) continue;
            if (c <= lo || c >= hi) { scalar = 0; break; }
            scalar *= c < peak ? (double)(c - lo) / (peak - lo) : (double)(hi - c) / (hi - peak);
        }
        sum += scalar * delta;
    }
    return sum;
}

static hb_position_t h_advance(hb_font_t *font, void *font_data, hb_codepoint_t glyph, void *user_data)
{
    var_data *v = font_data;
    unsigned len, hlen;
    const uint8_t *m = (const uint8_t *)hb_blob_get_data(v->hmtx, &len), *h = (const uint8_t *)hb_blob_get_data(v->hhea, &hlen);
    unsigned n = hlen >= 36 ? u16(h + 34) : 0;
    if (!n || 4 * n > len || glyph >= hb_face_get_glyph_count(hb_font_get_face(font))) return 0;
    double a = u16(m + 4 * (glyph < n ? glyph : n - 1)) + advance_delta(v, glyph);
    int scale;
    hb_font_get_scale(font, &scale, NULL);
    return (hb_position_t)lrint(a * scale / hb_face_get_upem(hb_font_get_face(font)));
}

static hb_font_funcs_t *var_funcs;
static pthread_once_t var_once = PTHREAD_ONCE_INIT;
static void make_funcs(void)
{
    var_funcs = hb_font_funcs_create();
    hb_font_funcs_set_glyph_h_advance_func(var_funcs, h_advance, NULL, NULL);
    hb_font_funcs_make_immutable(var_funcs);
}

/* a font away from its default with an HVAR table gets fractional advances, for the calls and for shaping */
hb_font_t *ct_variation_font(hb_font_t *font)
{
    unsigned n = 0;
    const int *c = hb_font_get_var_coords_normalized(font, &n);
    unsigned moved = 0;
    for (unsigned i = 0; i < n; i++) moved |= c[i] != 0;
    if (!moved) return font;
    hb_face_t *face = hb_font_get_face(font);
    var_data *v = calloc(1, sizeof *v);
    v->hvar = hb_face_reference_table(face, HB_TAG('H', 'V', 'A', 'R'));
    if (!hb_blob_get_length(v->hvar)) { var_free(v); return font; }
    v->hmtx = hb_face_reference_table(face, HB_TAG('h', 'm', 't', 'x'));
    v->hhea = hb_face_reference_table(face, HB_TAG('h', 'h', 'e', 'a'));
    v->ncoords = n < 64 ? n : 64;
    memcpy(v->coords, c, v->ncoords * sizeof *c);
    pthread_once(&var_once, make_funcs);
    hb_font_t *sub = hb_font_create_sub_font(font);
    hb_font_set_funcs(sub, var_funcs, v, var_free);
    hb_font_destroy(font);
    return sub;
}
