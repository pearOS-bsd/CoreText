/* CTFontDescriptor, CTFontCollection, CTFontManager.  BSD-2-Clause. */
#include "ct_int.h"
#include <limits.h>

CTFontDescriptorRef ct_desc_new(CFDictionaryRef attrs, ct_face *face)
{
    struct __CTFontDescriptor *d = ct_new(CT_DESC, sizeof *d);
    d->attrs = attrs ? CFDictionaryCreateCopy(NULL, attrs) : CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    d->face = face;
    return d;
}
void ct_desc_fin(void *o)
{
    struct __CTFontDescriptor *d = o;
    CFRelease(d->attrs);
    if (d->client) CFRelease(d->client);
}
CFTypeRef CTFontDescriptorGetClientObject(CTFontDescriptorRef d) { return d ? ((const struct __CTFontDescriptor *)d)->client : NULL; }
void CTFontDescriptorSetClientObject(CTFontDescriptorRef d, CFTypeRef object)
{
    struct __CTFontDescriptor *desc = (struct __CTFontDescriptor *)d;
    if (!desc || desc->client == object) return;
    CFTypeRef old = desc->client;
    desc->client = object ? CFRetain(object) : NULL;
    if (old) CFRelease(old);
}
Boolean ct_desc_equal(CFTypeRef a, CFTypeRef b)
{
    const struct __CTFontDescriptor *x = a, *y = b;
    return x->face == y->face && CFEqual(x->attrs, y->attrs);
}
CFTypeID CTFontDescriptorGetTypeID(void) { return ct_typeid(CT_DESC); }

static int num(CFDictionaryRef d, CFStringRef k, double *out)
{
    CFTypeRef v = d ? CFDictionaryGetValue(d, k) : NULL;
    return v && CFGetTypeID(v) == CFNumberGetTypeID() && CFNumberGetValue(v, kCFNumberDoubleType, out);
}
static CFStringRef str(CFDictionaryRef d, CFStringRef k)
{
    CFTypeRef v = d ? CFDictionaryGetValue(d, k) : NULL;
    return v && CFGetTypeID(v) == CFStringGetTypeID() ? v : NULL;
}

/* kCTFontWeightTrait's scale against the weight class of OS/2 */
static const double wt[][2] = { {-0.8, 100}, {-0.6, 200}, {-0.4, 300}, {0, 400}, {0.23, 500}, {0.3, 600}, {0.4, 700}, {0.56, 800}, {0.62, 900} };
static double weight_trait(int cls)
{
    if (cls <= 100) return wt[0][0];
    for (int i = 1; i < 9; i++)
        if (cls <= wt[i][1]) return wt[i - 1][0] + (wt[i][0] - wt[i - 1][0]) * (cls - wt[i - 1][1]) / (wt[i][1] - wt[i - 1][1]);
    return wt[8][0];
}
static int weight_class(double t)
{
    int best = 400;
    double d = 1e9;
    for (int i = 0; i < 9; i++) if (fabs(wt[i][0] - t) < d) { d = fabs(wt[i][0] - t); best = (int)wt[i][1]; }
    return best;
}

/* OS/2 sFamilyClass; fonts that leave it 0: by PANOSE, then by the families macOS knows without either */
static int family_class(const ct_face *f)
{
    if (f->family_class) return f->family_class;
    hb_blob_t *b = hb_face_reference_table(f->face, HB_TAG('O', 'S', '/', '2'));
    unsigned n;
    const uint8_t *t = (const uint8_t *)hb_blob_get_data(b, &n);
    int family = n > 33 ? t[32] : 0, serif = n > 33 ? t[33] : 0;
    hb_blob_destroy(b);
    if (family == 2 && serif >= 11) return 8;
    static const struct { const char *name; int cls; } known[] = { {"Helvetica", 8}, {"Times", 1}, {"Palatino", 1}, {"Courier", 5},
        {"Didot", 3}, {"Monaco", 8}, {"Optima", 8} };
    for (unsigned i = 0; i < sizeof known / sizeof known[0]; i++) {
        CFStringRef k = CFStringCreateWithCString(NULL, known[i].name, kCFStringEncodingUTF8);
        bool is = CFStringHasPrefix(f->family, k);
        CFRelease(k);
        if (is) return known[i].cls;
    }
    return 0;
}

static uint32_t traits_of(const ct_face *f)
{
    uint32_t t = 0;
    if (f->italic) t |= kCTFontItalicTrait;
    if (f->bold) t |= kCTFontBoldTrait;
    if (f->width_class > 5) t |= kCTFontExpandedTrait;
    if (f->width_class < 5) t |= kCTFontCondensedTrait;
    if (f->mono || CFStringHasPrefix(f->family, CFSTR("Courier")) || CFEqual(f->family, CFSTR("Monaco"))) t |= kCTFontMonoSpaceTrait;
    if (f->color) t |= kCTFontColorGlyphsTrait;
    static const uint8_t map[16] = { 0, 1, 2, 3, 4, 5, 0, 7, 8, 9, 10, 0, 12, 0, 0, 0 };
    t |= (uint32_t)map[family_class(f) & 15] << kCTFontClassMaskShift;
    return t;
}

/* the face the attributes ask for: by name, else by family and traits; NULL when nothing matches */
static ct_face *match(CFDictionaryRef a)
{
    CFStringRef name = str(a, kCTFontNameAttribute), family = str(a, kCTFontFamilyNameAttribute), display = str(a, kCTFontDisplayNameAttribute);
    ct_face *f = NULL;
    CFTypeRef url = a ? CFDictionaryGetValue(a, kCTFontURLAttribute) : NULL;
    if (url && CFGetTypeID(url) == CFURLGetTypeID()) {
        char p[PATH_MAX];
        CFArrayRef l = CFURLGetFileSystemRepresentation(url, true, (UInt8 *)p, sizeof p) ? ct_faces_of_file(p) : NULL;
        for (CFIndex i = 0; l && i < CFArrayGetCount(l); i++) {
            ct_face *x = (ct_face *)CFArrayGetValueAtIndex(l, i);
            if (!name || CFEqual(x->ps, name)) return x;
        }
    }
    if (name && (f = ct_face_by_name(name))) return f;
    if (!family && !display && !name) return NULL;
    if (display && (f = ct_face_by_name(display))) return f;
    if (family) {
        int weight = 400, italic = 0;
        double v;
        CFTypeRef t = CFDictionaryGetValue(a, kCTFontTraitsAttribute);
        if (t && CFGetTypeID(t) == CFDictionaryGetTypeID()) {
            if (num(t, kCTFontSymbolicTrait, &v)) { italic = ((uint32_t)v & kCTFontItalicTrait) != 0; if ((uint32_t)v & kCTFontBoldTrait) weight = 700; }
            if (num(t, kCTFontWeightTrait, &v)) weight = weight_class(v);
            if (num(t, kCTFontSlantTrait, &v) && v > 0) italic = 1;
        }
        CFStringRef style = str(a, kCTFontStyleNameAttribute);
        if (style) {
            CFArrayRef all = ct_faces_all();
            for (CFIndex i = 0; i < CFArrayGetCount(all); i++) {
                ct_face *x = (ct_face *)CFArrayGetValueAtIndex(all, i);
                if (CFStringCompare(x->family, family, kCFCompareCaseInsensitive) == 0 && CFStringCompare(x->style, style, kCFCompareCaseInsensitive) == 0) return x;
            }
        }
        return ct_face_by_family(family, weight, italic);
    }
    return NULL;
}

ct_face *ct_desc_resolve(CTFontDescriptorRef d)
{
    struct __CTFontDescriptor *s = (struct __CTFontDescriptor *)d;
    if (!s) return NULL;
    if (!s->face) s->face = match(s->attrs);
    return s->face;
}

CTFontDescriptorRef CTFontDescriptorCreateWithAttributes(CFDictionaryRef attributes) { return ct_desc_new(attributes, NULL); }

CTFontDescriptorRef CTFontDescriptorCreateWithNameAndSize(CFStringRef name, CGFloat size)
{
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (name) CFDictionarySetValue(d, kCTFontNameAttribute, name);
    if (size != 0) {
        CFNumberRef n = CFNumberCreate(NULL, kCFNumberCGFloatType, &size);
        CFDictionarySetValue(d, kCTFontSizeAttribute, n);
        CFRelease(n);
    }
    CTFontDescriptorRef r = ct_desc_new(d, NULL);
    CFRelease(d);
    return r;
}

static void merge_one(const void *k, const void *v, void *ctx) { CFDictionarySetValue(ctx, k, v); }

CTFontDescriptorRef CTFontDescriptorCreateCopyWithAttributes(CTFontDescriptorRef original, CFDictionaryRef attributes)
{
    if (!original) return NULL;
    CFMutableDictionaryRef d = CFDictionaryCreateMutableCopy(NULL, 0, original->attrs);
    if (attributes) CFDictionaryApplyFunction(attributes, merge_one, d);
    /* a new name or family asks for another face */
    int other = attributes && (CFDictionaryContainsKey(attributes, kCTFontNameAttribute) || CFDictionaryContainsKey(attributes, kCTFontFamilyNameAttribute)
                               || CFDictionaryContainsKey(attributes, kCTFontTraitsAttribute) || CFDictionaryContainsKey(attributes, kCTFontStyleNameAttribute));
    if (other && original->face && !CFDictionaryContainsKey(attributes, kCTFontNameAttribute)) {
        CFDictionaryRemoveValue(d, kCTFontNameAttribute);
        if (!CFDictionaryContainsKey(d, kCTFontFamilyNameAttribute)) CFDictionarySetValue(d, kCTFontFamilyNameAttribute, original->face->family);
    }
    CTFontDescriptorRef r = ct_desc_new(d, other ? NULL : original->face);
    CFRelease(d);
    return r;
}

CTFontDescriptorRef CTFontDescriptorCreateCopyWithSymbolicTraits(CTFontDescriptorRef original, CTFontSymbolicTraits value, CTFontSymbolicTraits mask)
{
    ct_face *f = ct_desc_resolve(original);
    if (!f) return NULL;
    uint32_t want = (traits_of(f) & ~mask) | (value & mask);
    ct_face *best = ct_face_by_family(f->family, (want & kCTFontBoldTrait) ? (f->bold ? f->weight : 700) : (f->bold ? 400 : f->weight), (want & kCTFontItalicTrait) != 0);
    if (!best || ((traits_of(best) ^ want) & mask & (kCTFontItalicTrait | kCTFontBoldTrait | kCTFontMonoSpaceTrait | kCTFontCondensedTrait | kCTFontExpandedTrait)))
        return NULL;
    CFMutableDictionaryRef d = CFDictionaryCreateMutableCopy(NULL, 0, original->attrs);
    CFDictionarySetValue(d, kCTFontNameAttribute, best->ps);
    CFDictionaryRemoveValue(d, kCTFontTraitsAttribute);
    CTFontDescriptorRef r = ct_desc_new(d, best);
    CFRelease(d);
    return r;
}

static void set_in_dict_attr(CFMutableDictionaryRef d, CFStringRef key, CFTypeRef k, CFTypeRef v)
{
    CFDictionaryRef old = CFDictionaryGetValue(d, key);
    CFMutableDictionaryRef m = old ? CFDictionaryCreateMutableCopy(NULL, 0, old) : CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(m, k, v);
    CFDictionarySetValue(d, key, m);
    CFRelease(m);
}

CTFontDescriptorRef CTFontDescriptorCreateCopyWithVariation(CTFontDescriptorRef original, CFNumberRef identifier, CGFloat value)
{
    if (!original || !identifier) return NULL;
    CFMutableDictionaryRef d = CFDictionaryCreateMutableCopy(NULL, 0, original->attrs);
    CFNumberRef v = CFNumberCreate(NULL, kCFNumberCGFloatType, &value);
    set_in_dict_attr(d, kCTFontVariationAttribute, identifier, v);
    CFRelease(v);
    CTFontDescriptorRef r = ct_desc_new(d, original->face);
    CFRelease(d);
    return r;
}

CTFontDescriptorRef CTFontDescriptorCreateCopyWithFeature(CTFontDescriptorRef original, CFNumberRef type, CFNumberRef selector)
{
    if (!original || !type || !selector) return NULL;
    CFMutableDictionaryRef d = CFDictionaryCreateMutableCopy(NULL, 0, original->attrs);
    const void *k[] = { kCTFontFeatureTypeIdentifierKey, kCTFontFeatureSelectorIdentifierKey }, *v[] = { type, selector };
    CFDictionaryRef one = CFDictionaryCreate(NULL, k, v, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFArrayRef old = CFDictionaryGetValue(d, kCTFontFeatureSettingsAttribute);
    CFMutableArrayRef a = old ? CFArrayCreateMutableCopy(NULL, 0, old) : CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    CFArrayAppendValue(a, one);
    CFDictionarySetValue(d, kCTFontFeatureSettingsAttribute, a);
    CFRelease(one);
    CFRelease(a);
    CTFontDescriptorRef r = ct_desc_new(d, original->face);
    CFRelease(d);
    return r;
}

/* AAT feature type and selector to the OpenType feature it stands for */
static const struct { int type, sel; const char *tag; int on; } aat[] = {
    {1, 2, "liga", 1}, {1, 3, "liga", 0}, {1, 4, "dlig", 1}, {1, 5, "dlig", 0},
    {6, 0, "tnum", 1}, {6, 1, "pnum", 1}, {21, 0, "onum", 1}, {21, 1, "lnum", 1},
    {11, 1, "afrc", 1}, {11, 2, "frac", 1}, {10, 1, "sups", 1}, {10, 2, "subs", 1}, {10, 4, "sinf", 1},
    {37, 1, "smcp", 1}, {38, 1, "c2sc", 1}, {14, 4, "zero", 1}, {14, 5, "zero", 0},
    {8, 2, "swsh", 1}, {33, 0, "kern", 1}, {33, 1, "kern", 0}, {22, 1, "case", 1}, {36, 0, "calt", 1}, {36, 1, "calt", 0},
};

void ct_features_from_attributes(CFDictionaryRef attrs, hb_feature_t *f, unsigned *n, unsigned max)
{
    CFArrayRef a = attrs ? CFDictionaryGetValue(attrs, kCTFontFeatureSettingsAttribute) : NULL;
    for (CFIndex i = 0; a && i < CFArrayGetCount(a) && *n < max; i++) {
        CFDictionaryRef d = CFArrayGetValueAtIndex(a, i);
        double type, sel, val = 1;
        CFStringRef tag = str(d, kCTFontOpenTypeFeatureTag);
        char t[8] = "";
        if (tag && CFStringGetCString(tag, t, sizeof t, kCFStringEncodingASCII)) {
            num(d, kCTFontOpenTypeFeatureValue, &val);
            f[*n].tag = hb_tag_from_string(t, -1);
            f[*n].value = (uint32_t)val;
        } else if (num(d, kCTFontFeatureTypeIdentifierKey, &type) && num(d, kCTFontFeatureSelectorIdentifierKey, &sel)) {
            unsigned k;
            for (k = 0; k < sizeof aat / sizeof aat[0]; k++) if (aat[k].type == (int)type && aat[k].sel == (int)sel) break;
            if (k < sizeof aat / sizeof aat[0]) { f[*n].tag = hb_tag_from_string(aat[k].tag, -1); f[*n].value = aat[k].on; }
            else if ((int)type == 35 && (int)sel >= 2 && (int)sel <= 41) {   /* stylistic sets */
                f[*n].tag = HB_TAG('s', 's', '0' + (int)sel / 2 / 10, '0' + (int)sel / 2 % 10);
                f[*n].value = !((int)sel & 1);
            } else continue;
        } else continue;
        f[*n].start = 0;
        f[*n].end = (unsigned)-1;
        (*n)++;
    }
}

static CFNumberRef cfint(long long v) { return CFNumberCreate(NULL, kCFNumberLongLongType, &v); }

CFTypeRef CTFontDescriptorCopyAttribute(CTFontDescriptorRef descriptor, CFStringRef attribute)
{
    if (!descriptor || !attribute) return NULL;
    ct_face *f = ct_desc_resolve(descriptor);
    if (f) {
        if (CFEqual(attribute, kCTFontNameAttribute)) return CFRetain(f->ps);
        if (CFEqual(attribute, kCTFontFamilyNameAttribute)) return CFRetain(f->family);
        if (CFEqual(attribute, kCTFontStyleNameAttribute)) return CFRetain(f->style);
        if (CFEqual(attribute, kCTFontDisplayNameAttribute)) return CFRetain(f->full);
        if (CFEqual(attribute, kCTFontURLAttribute) && f->path)
            return CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)f->path, strlen(f->path), false);
        if (CFEqual(attribute, kCTFontTraitsAttribute)) {
            double w = weight_trait(f->weight), width = (f->width_class - 5) * 0.1, slant = 0;
            CFNumberRef s = cfint(traits_of(f));
            hb_blob_t *b = hb_face_reference_table(f->face, HB_TAG('p', 'o', 's', 't'));
            unsigned n;
            const uint8_t *t = (const uint8_t *)hb_blob_get_data(b, &n);
            if (n >= 8) slant = -(int32_t)((uint32_t)t[4] << 24 | t[5] << 16 | t[6] << 8 | t[7]) / 65536.0 / 180;
            hb_blob_destroy(b);
            CFNumberRef wn = CFNumberCreate(NULL, kCFNumberDoubleType, &w), dn = CFNumberCreate(NULL, kCFNumberDoubleType, &width), sn = CFNumberCreate(NULL, kCFNumberDoubleType, &slant);
            const void *k[] = { kCTFontSymbolicTrait, kCTFontWeightTrait, kCTFontWidthTrait, kCTFontSlantTrait }, *v[] = { s, wn, dn, sn };
            CFDictionaryRef r = CFDictionaryCreate(NULL, k, v, 4, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFRelease(s); CFRelease(wn); CFRelease(dn); CFRelease(sn);
            return r;
        }
    }
    CFTypeRef v = CFDictionaryGetValue(descriptor->attrs, attribute);
    return v ? CFRetain(v) : NULL;
}

CFDictionaryRef CTFontDescriptorCopyAttributes(CTFontDescriptorRef descriptor)
{
    return descriptor ? CFDictionaryCreateCopy(NULL, descriptor->attrs) : NULL;
}

CFTypeRef CTFontDescriptorCopyLocalizedAttribute(CTFontDescriptorRef descriptor, CFStringRef attribute, CFStringRef *language)
{
    if (language) *language = NULL;
    return CTFontDescriptorCopyAttribute(descriptor, attribute);
}

CTFontDescriptorRef CTFontDescriptorCreateMatchingFontDescriptor(CTFontDescriptorRef descriptor, CFSetRef mandatoryAttributes)
{
    ct_face *f = descriptor ? ct_desc_resolve(descriptor) : NULL;
    if (!f) return NULL;
    CFMutableDictionaryRef d = CFDictionaryCreateMutableCopy(NULL, 0, descriptor->attrs);
    CFDictionarySetValue(d, kCTFontNameAttribute, f->ps);
    CTFontDescriptorRef r = ct_desc_new(d, f);
    CFRelease(d);
    return r;
}

static CFArrayRef descriptors_of(CFArrayRef faces, CFStringRef family)
{
    CFMutableArrayRef r = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (CFIndex i = 0; faces && i < CFArrayGetCount(faces); i++) {
        ct_face *f = (ct_face *)CFArrayGetValueAtIndex(faces, i);
        if (family && CFStringCompare(f->family, family, kCFCompareCaseInsensitive)) continue;
        const void *k = kCTFontNameAttribute, *v = f->ps;
        CFDictionaryRef a = CFDictionaryCreate(NULL, &k, &v, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CTFontDescriptorRef d = ct_desc_new(a, f);
        CFArrayAppendValue(r, d);
        CFRelease(d);
        CFRelease(a);
    }
    if (!CFArrayGetCount(r)) { CFRelease(r); return NULL; }
    return r;
}

CFArrayRef CTFontDescriptorCreateMatchingFontDescriptors(CTFontDescriptorRef descriptor, CFSetRef mandatoryAttributes)
{
    if (!descriptor) return NULL;
    CFStringRef family = str(descriptor->attrs, kCTFontFamilyNameAttribute);
    if (family && !str(descriptor->attrs, kCTFontNameAttribute)) return descriptors_of(ct_faces_all(), family);
    CTFontDescriptorRef one = CTFontDescriptorCreateMatchingFontDescriptor(descriptor, mandatoryAttributes);
    if (!one) return NULL;
    CFArrayRef r = CFArrayCreate(NULL, (const void **)&one, 1, &kCFTypeArrayCallBacks);
    CFRelease(one);
    return r;
}

/* ---- collections ---- */
struct __CTFontCollection { ct_cfbase base; CFArrayRef queries; CFDictionaryRef attributes; };
void ct_collection_fin(void *o) { struct __CTFontCollection *c = o; if (c->queries) CFRelease(c->queries); if (c->attributes) CFRelease(c->attributes); }
CFTypeID CTFontCollectionGetTypeID(void) { return ct_typeid(CT_COLLECTION); }
CTFontCollectionRef CTFontCollectionCreateWithFontDescriptors(CFArrayRef queryDescriptors, CFDictionaryRef options)
{
    struct __CTFontCollection *c = ct_new(CT_COLLECTION, sizeof *c);
    c->queries = queryDescriptors ? CFArrayCreateCopy(NULL, queryDescriptors) : NULL;
    return c;
}
CTFontCollectionRef CTFontCollectionCreateFromAvailableFonts(CFDictionaryRef options) { return CTFontCollectionCreateWithFontDescriptors(NULL, options); }
CFArrayRef CTFontCollectionCreateMatchingFontDescriptors(CTFontCollectionRef collection)
{
    if (!collection) return NULL;
    if (!collection->queries) return descriptors_of(ct_faces_all(), NULL);
    CFMutableArrayRef r = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (CFIndex i = 0; i < CFArrayGetCount(collection->queries); i++) {
        CFArrayRef a = CTFontDescriptorCreateMatchingFontDescriptors(CFArrayGetValueAtIndex(collection->queries, i), NULL);
        if (a) { CFArrayAppendArray(r, a, CFRangeMake(0, CFArrayGetCount(a))); CFRelease(a); }
    }
    if (!CFArrayGetCount(r)) { CFRelease(r); return NULL; }
    return r;
}

/* the attributes are only what was set here: the options of the constructor do not show */
CFDictionaryRef CTFontCollectionCopyAttributes(CTFontCollectionRef collection)
{
    if (!collection) return NULL;
    CFDictionaryRef a = ((const struct __CTFontCollection *)collection)->attributes;
    return a ? CFRetain(a) : CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}
void CTFontCollectionSetAttributes(CTFontCollectionRef collection, CFDictionaryRef attributes)
{
    if (!collection) return;
    struct __CTFontCollection *c = (void *)collection;
    CFDictionaryRef copy = attributes ? CFDictionaryCreateCopy(NULL, attributes) : NULL;
    if (c->attributes) CFRelease(c->attributes);
    c->attributes = copy;
}
CTMutableFontCollectionRef CTFontCollectionCreateMutableCopy(CTFontCollectionRef original)
{
    if (!original) return NULL;
    const struct __CTFontCollection *o = (const void *)original;
    struct __CTFontCollection *c = (void *)CTFontCollectionCreateWithFontDescriptors(o->queries, NULL);
    if (o->attributes) c->attributes = CFRetain(o->attributes);
    return (CTMutableFontCollectionRef)c;
}
/* measured: nothing without an options dictionary */
CFArrayRef CTFontCollectionCreateMatchingFontDescriptorsWithOptions(CTFontCollectionRef collection, CFDictionaryRef options)
{
    return options ? CTFontCollectionCreateMatchingFontDescriptors(collection) : NULL;
}

/* ---- the font manager: registration lasts as long as the process (there is no fontd here) ---- */
static int url_path(CFURLRef url, char *p, size_t n) { return url && CFURLGetFileSystemRepresentation(url, true, (UInt8 *)p, n); }

static void set_error(CFErrorRef *error, CFIndex code)
{
    if (error) *error = CFErrorCreate(NULL, CFSTR("com.apple.CoreText.CTFontManagerErrorDomain"), code, NULL);
}

bool CTFontManagerRegisterFontsForURL(CFURLRef fontURL, CTFontManagerScope scope, CFErrorRef *error)
{
    char p[PATH_MAX];
    if (error) *error = NULL;
    if (url_path(fontURL, p, sizeof p) && ct_face_register_file(p)) return true;
    set_error(error, kCTFontManagerErrorFileNotFound);
    return false;
}
bool CTFontManagerUnregisterFontsForURL(CFURLRef fontURL, CTFontManagerScope scope, CFErrorRef *error)
{
    char p[PATH_MAX];
    if (error) *error = NULL;
    if (url_path(fontURL, p, sizeof p) && ct_face_unregister_file(p)) return true;
    set_error(error, kCTFontManagerErrorNotRegistered);
    return false;
}
CFArrayRef CTFontManagerCreateFontDescriptorsFromURL(CFURLRef fileURL)
{
    char p[PATH_MAX];
    return url_path(fileURL, p, sizeof p) ? descriptors_of(ct_faces_of_file(p), NULL) : NULL;
}
CTFontDescriptorRef CTFontManagerCreateFontDescriptorFromData(CFDataRef data)
{
    CFArrayRef f = ct_faces_of_data(data);
    CFArrayRef d = descriptors_of(f, NULL);
    CTFontDescriptorRef r = d ? (CTFontDescriptorRef)CFRetain(CFArrayGetValueAtIndex(d, 0)) : NULL;
    if (d) CFRelease(d);
    if (f) CFRelease(f);
    return r;
}
CFArrayRef CTFontManagerCreateFontDescriptorsFromData(CFDataRef data)
{
    CFArrayRef f = ct_faces_of_data(data);
    CFArrayRef d = descriptors_of(f, NULL);
    if (f) CFRelease(f);
    return d ? d : CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
}
static CFComparisonResult cmp_str(const void *a, const void *b, void *c) { return CFStringCompare(a, b, 0); }
static CFArrayRef names(int family)
{
    CFArrayRef all = ct_faces_all();
    CFMutableSetRef set = CFSetCreateMutable(NULL, 0, &kCFTypeSetCallBacks);
    CFMutableArrayRef r = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (CFIndex i = 0; i < CFArrayGetCount(all); i++) {
        const ct_face *f = CFArrayGetValueAtIndex(all, i);
        CFStringRef n = family ? f->family : f->ps;
        if (CFStringHasPrefix(n, CFSTR(".")) || CFSetContainsValue(set, n)) continue;
        CFSetAddValue(set, n);
        CFArrayAppendValue(r, n);
    }
    CFRelease(set);
    CFArraySortValues(r, CFRangeMake(0, CFArrayGetCount(r)), cmp_str, NULL);
    return r;
}
CFArrayRef CTFontManagerCopyAvailableFontFamilyNames(void) { return names(1); }
CFArrayRef CTFontManagerCopyAvailablePostScriptNames(void) { return names(0); }

CTFontDescriptorRef CTFontDescriptorCreateWithAttributesAndOptions(CFDictionaryRef attributes, CFOptionFlags options) { return ct_desc_new(attributes, NULL); }

CTFontSymbolicTraits CTFontDescriptorGetSymbolicTraits(CTFontDescriptorRef descriptor)
{
    ct_face *f = ct_desc_resolve(descriptor);
    return f ? (CTFontSymbolicTraits)traits_of(f) : 0;
}
