/* Font files: faces, their names, and the list of installed fonts.  Files are mapped and read with HarfBuzz.
 * BSD-2-Clause. */
#include "ct_int.h"
#include <dirent.h>
#include <sys/stat.h>
#include <stdio.h>
#include <limits.h>

static pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
static ct_face *faces;          /* every face seen */
static int scanned;

CFStringRef ct_face_name(const ct_face *f, hb_ot_name_id_t id)
{
    uint16_t buf[1024];
    unsigned n = 1024;
    hb_language_t en = hb_language_from_string("en", -1);
    if (!hb_ot_name_get_utf16(f->face, id, en, &n, buf) && (n = 1024, !hb_ot_name_get_utf16(f->face, id, HB_LANGUAGE_INVALID, &n, buf)))
        return NULL;
    return n ? CFStringCreateWithCharacters(NULL, buf, n) : NULL;
}

static uint16_t be16(const char *p) { return (uint16_t)((uint8_t)p[0] << 8 | (uint8_t)p[1]); }

static const char *table(hb_face_t *face, const char *tag, hb_blob_t **blob, unsigned *len)
{
    *blob = hb_face_reference_table(face, hb_tag_from_string(tag, 4));
    return hb_blob_get_data(*blob, len);
}

static void style_of(ct_face *f)
{
    hb_blob_t *b;
    unsigned n;
    const char *t = table(f->face, "OS/2", &b, &n);
    f->weight = 400;
    f->width_class = 5;
    if (n >= 64) {
        f->weight = be16(t + 4);
        f->width_class = be16(t + 6);
        f->family_class = (uint8_t)t[30];
        unsigned sel = be16(t + 62);
        f->italic = sel & 1;
        f->bold = (sel >> 5) & 1;
    }
    hb_blob_destroy(b);
    t = table(f->face, "head", &b, &n);
    if (n >= 46) { unsigned mac = be16(t + 44); if (mac & 1) f->bold = 1; if (mac & 2) f->italic = 1; }
    hb_blob_destroy(b);
    t = table(f->face, "post", &b, &n);
    if (n >= 16) f->mono = (t[12] | t[13] | t[14] | t[15]) != 0;
    hb_blob_destroy(b);
    f->color = hb_ot_color_has_paint(f->face) || hb_ot_color_has_layers(f->face) || hb_ot_color_has_png(f->face) || hb_ot_color_has_svg(f->face);
}

static void names_of(ct_face *f)
{
    f->family = ct_face_name(f, 16);
    if (!f->family) f->family = ct_face_name(f, HB_OT_NAME_ID_FONT_FAMILY);
    f->style = ct_face_name(f, 17);
    if (!f->style) f->style = ct_face_name(f, HB_OT_NAME_ID_FONT_SUBFAMILY);
    f->full = ct_face_name(f, HB_OT_NAME_ID_FULL_NAME);
    f->ps = ct_face_name(f, HB_OT_NAME_ID_POSTSCRIPT_NAME);
    if (!f->family) f->family = CFSTR("Unknown");
    if (!f->style) f->style = CFSTR("Regular");
    if (!f->full) f->full = CFRetain(f->family);
    if (!f->ps) f->ps = CFRetain(f->full);
}

static ct_face *face_add(hb_face_t *hf, const char *path, unsigned index, int instance)
{
    ct_face *f = calloc(1, sizeof *f);
    f->face = hb_face_reference(hf);
    f->path = path ? strdup(path) : NULL;
    f->index = index;
    f->instance = instance;
    names_of(f);
    style_of(f);
    if (instance >= 0) {
        hb_ot_name_id_t ps = hb_ot_var_named_instance_get_postscript_name_id(hf, instance);
        hb_ot_name_id_t sub = hb_ot_var_named_instance_get_subfamily_name_id(hf, instance);
        CFStringRef s = sub != HB_OT_NAME_ID_INVALID ? ct_face_name(f, sub) : NULL;
        if (s) {
            f->style = s;
            f->full = CFStringCreateWithFormat(NULL, NULL, CFSTR("%@ %@"), f->family, s);
        }
        CFStringRef p = ps != HB_OT_NAME_ID_INVALID ? ct_face_name(f, ps) : NULL;
        if (p) f->ps = p;
        else if (s) f->ps = CFStringCreateWithFormat(NULL, NULL, CFSTR("%@-%@"), f->family, s);
        unsigned n = 16;
        float c[16];
        hb_ot_var_named_instance_get_design_coords(hf, instance, &n, c);
        for (unsigned i = 0; i < n; i++) {
            hb_ot_var_axis_info_t a;
            unsigned one = 1;
            hb_ot_var_get_axis_infos(hf, i, &one, &a);
            if (a.tag == HB_TAG('w', 'g', 'h', 't')) { f->weight = (int)c[i]; f->bold = c[i] >= 600; }
        }
    }
    f->next = faces;
    faces = f;
    return f;
}

/* every face and named instance of a blob, appended to `out` */
static void faces_of_blob(hb_blob_t *blob, const char *path, CFMutableArrayRef out)
{
    unsigned count = hb_face_count(blob);
    for (unsigned i = 0; i < count; i++) {
        hb_face_t *hf = hb_face_create(blob, i);
        if (hb_face_get_glyph_count(hf)) {
            /* a variable font is listed as its named instances, as Apple lists it */
            unsigned ni = hb_ot_var_get_named_instance_count(hf);
            for (unsigned k = 0; k < ni; k++) CFArrayAppendValue(out, face_add(hf, path, i, (int)k));
            if (!ni) CFArrayAppendValue(out, face_add(hf, path, i, -1));
        }
        hb_face_destroy(hf);
    }
}

static CFMutableDictionaryRef files;    /* path -> array of ct_face* */

CFArrayRef ct_faces_of_file(const char *path)
{
    pthread_mutex_lock(&lock);
    if (!files) files = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFStringRef key = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    CFArrayRef a = key ? CFDictionaryGetValue(files, key) : NULL;
    if (key && !a) {
        hb_blob_t *blob = hb_blob_create_from_file_or_fail(path);
        if (blob) {
            CFMutableArrayRef m = CFArrayCreateMutable(NULL, 0, NULL);
            faces_of_blob(blob, path, m);
            hb_blob_destroy(blob);
            if (CFArrayGetCount(m)) { CFDictionarySetValue(files, key, m); a = m; }
            CFRelease(m);
        }
    }
    if (key) CFRelease(key);
    pthread_mutex_unlock(&lock);
    return a;
}

CFArrayRef ct_faces_of_data(CFDataRef data)
{
    if (!data) return NULL;
    pthread_mutex_lock(&lock);
    hb_blob_t *blob = hb_blob_create((const char *)CFDataGetBytePtr(data), (unsigned)CFDataGetLength(data), HB_MEMORY_MODE_DUPLICATE, NULL, NULL);
    CFMutableArrayRef m = CFArrayCreateMutable(NULL, 0, NULL);
    faces_of_blob(blob, NULL, m);
    hb_blob_destroy(blob);
    pthread_mutex_unlock(&lock);
    return m;
}

static CFMutableArrayRef all;

static void add_installed(const char *path)
{
    CFArrayRef a = ct_faces_of_file(path);
    if (a) CFArrayAppendArray(all, a, CFRangeMake(0, CFArrayGetCount(a)));
}

static void scan_dir(const char *dir, int depth)
{
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    char p[PATH_MAX];
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.' && (!e->d_name[1] || e->d_name[1] == '.')) continue;
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        struct stat st;
        if (stat(p, &st)) continue;
        if (S_ISDIR(st.st_mode)) { if (depth < 3) scan_dir(p, depth + 1); continue; }
        const char *x = strrchr(e->d_name, '.');
        if (x && (!strcasecmp(x, ".ttf") || !strcasecmp(x, ".otf") || !strcasecmp(x, ".ttc") || !strcasecmp(x, ".otc")))
            add_installed(p);
    }
    closedir(d);
}

CFArrayRef ct_faces_all(void)
{
    pthread_mutex_lock(&lock);
    if (!all) all = CFArrayCreateMutable(NULL, 0, NULL);
    if (!scanned) {
        scanned = 1;
        scan_dir("/System/Library/Fonts", 0);
        scan_dir("/Library/Fonts", 0);
        const char *home = getenv("HOME");
        if (home) { char p[PATH_MAX]; snprintf(p, sizeof p, "%s/Library/Fonts", home); scan_dir(p, 0); }
    }
    pthread_mutex_unlock(&lock);
    return all;
}

int ct_face_register_file(const char *path)
{
    pthread_mutex_lock(&lock);
    CFArrayRef a = ct_faces_of_file(path);
    if (a) {
        if (!all) all = CFArrayCreateMutable(NULL, 0, NULL);
        for (CFIndex i = 0; i < CFArrayGetCount(a); i++) {
            const void *f = CFArrayGetValueAtIndex(a, i);
            if (!CFArrayContainsValue(all, CFRangeMake(0, CFArrayGetCount(all)), f)) CFArrayAppendValue(all, f);
        }
    }
    pthread_mutex_unlock(&lock);
    return a != NULL;
}

int ct_face_unregister_file(const char *path)
{
    int found = 0;
    pthread_mutex_lock(&lock);
    for (CFIndex i = all ? CFArrayGetCount(all) - 1 : -1; i >= 0; i--) {
        const ct_face *f = CFArrayGetValueAtIndex(all, i);
        if (f->path && !strcmp(f->path, path)) { CFArrayRemoveValueAtIndex(all, i); found = 1; }
    }
    pthread_mutex_unlock(&lock);
    return found;
}

static int ci_equal(CFStringRef a, CFStringRef b) { return CFStringCompare(a, b, kCFCompareCaseInsensitive) == kCFCompareEqualTo; }

ct_face *ct_face_by_family(CFStringRef family, int weight, int italic)
{
    CFArrayRef a = ct_faces_all();
    ct_face *best = NULL;
    long score = LONG_MAX;
    pthread_mutex_lock(&lock);
    for (CFIndex i = 0; i < CFArrayGetCount(a); i++) {
        ct_face *f = (ct_face *)CFArrayGetValueAtIndex(a, i);
        if (!ci_equal(f->family, family)) continue;
        long s = labs((long)f->weight - weight) + (!f->italic != !italic ? 2000 : 0) + labs((long)f->width_class - 5) * 1000;
        if (s < score) { score = s; best = f; }
    }
    pthread_mutex_unlock(&lock);
    return best;
}

ct_face *ct_face_by_name(CFStringRef name)
{
    if (!name) return NULL;
    CFArrayRef a = ct_faces_all();
    ct_face *r = NULL;
    pthread_mutex_lock(&lock);
    CFIndex n = CFArrayGetCount(a);
    for (CFIndex i = 0; i < n && !r; i++) { ct_face *f = (ct_face *)CFArrayGetValueAtIndex(a, i); if (ci_equal(f->ps, name)) r = f; }
    for (CFIndex i = 0; i < n && !r; i++) { ct_face *f = (ct_face *)CFArrayGetValueAtIndex(a, i); if (ci_equal(f->full, name)) r = f; }
    pthread_mutex_unlock(&lock);
    return r ? r : ct_face_by_family(name, 400, 0);
}

int ct_face_has(const ct_face *f, hb_codepoint_t c)
{
    hb_font_t *font = hb_font_create(f->face);
    hb_codepoint_t g;
    int r = hb_font_get_nominal_glyph(font, c, &g);
    hb_font_destroy(font);
    return r;
}
