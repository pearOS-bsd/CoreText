/* CTRunDelegate and CTRubyAnnotation: small data objects, no fonts needed.  BSD-2-Clause.  The edge cases (invalid enums, NULL
 * arguments, equality) are first guesses until test/ct_test.c has run against Apple's (macOS runner). */
#include <CoreText/CoreText.h>
#include <string.h>
#include "ct_obj.h"

/* ---- CTRunDelegate ---- */
struct ct_rd { ct_cfbase base; CTRunDelegateCallbacks cb; void *ref; };
static CFTypeID rd_id;
static void rd_fin(CFTypeRef o) { struct ct_rd *d = (struct ct_rd *)o; if (d->cb.dealloc) d->cb.dealloc(d->ref); }
CFTypeID CTRunDelegateGetTypeID(void) {
    static ct_cfclass cls;
    if (!rd_id) { cls.className = "CTRunDelegate"; cls.finalize = rd_fin; rd_id = ct_cf_register(&cls); }
    return rd_id;
}
CTRunDelegateRef CTRunDelegateCreate(const CTRunDelegateCallbacks *cb, void *refCon) {
    if (!cb || cb->version != kCTRunDelegateCurrentVersion) return NULL;
    struct ct_rd *d = (struct ct_rd *)ct_cf_create(kCFAllocatorDefault, CTRunDelegateGetTypeID(), (CFIndex)(sizeof *d - sizeof(ct_cfbase)), NULL);
    if (!d) return NULL;
    d->cb = *cb; d->ref = refCon;
    return (CTRunDelegateRef)d;
}
void *CTRunDelegateGetRefCon(CTRunDelegateRef d) { return d ? ((struct ct_rd *)d)->ref : NULL; }

/* ---- CTRubyAnnotation ---- */
struct ct_ruby { ct_cfbase base; CTRubyAlignment align; CTRubyOverhang over; CGFloat factor; CFStringRef text[kCTRubyPositionCount]; };
static CFTypeID ruby_id;
static void ruby_fin(CFTypeRef o) { struct ct_ruby *r = (struct ct_ruby *)o; for (int i = 0; i < kCTRubyPositionCount; i++) if (r->text[i]) CFRelease(r->text[i]); }
static Boolean ruby_eq(CFTypeRef a, CFTypeRef b) {
    struct ct_ruby *x = (struct ct_ruby *)a, *y = (struct ct_ruby *)b;
    if (x->align != y->align || x->over != y->over || x->factor != y->factor) return false;
    for (int i = 0; i < kCTRubyPositionCount; i++) if (!!x->text[i] != !!y->text[i] || (x->text[i] && !CFEqual(x->text[i], y->text[i]))) return false;
    return true;
}
static CFHashCode ruby_hash(CFTypeRef a) { struct ct_ruby *x = (struct ct_ruby *)a; return (CFHashCode)x->align * 31 + (CFHashCode)x->over; }
CFTypeID CTRubyAnnotationGetTypeID(void) {
    static ct_cfclass cls;
    if (!ruby_id) { cls.className = "CTRubyAnnotation"; cls.finalize = ruby_fin; cls.equal = ruby_eq; cls.hash = ruby_hash; ruby_id = ct_cf_register(&cls); }
    return ruby_id;
}
static struct ct_ruby *ruby_new(CTRubyAlignment a, CTRubyOverhang o, CGFloat f) {
    struct ct_ruby *r = (struct ct_ruby *)ct_cf_create(kCFAllocatorDefault, CTRubyAnnotationGetTypeID(), (CFIndex)(sizeof *r - sizeof(ct_cfbase)), NULL);
    if (r) { r->align = a; r->over = o; r->factor = f; }
    return r;
}
CTRubyAnnotationRef CTRubyAnnotationCreate(CTRubyAlignment a, CTRubyOverhang o, CGFloat factor, CFStringRef text[kCTRubyPositionCount]) {
    struct ct_ruby *r = ruby_new(a, o, factor);
    if (!r) return NULL;
    for (int i = 0; text && i < kCTRubyPositionCount; i++) r->text[i] = text[i] ? CFStringCreateCopy(kCFAllocatorDefault, text[i]) : NULL;
    return (CTRubyAnnotationRef)r;
}
CTRubyAnnotationRef CTRubyAnnotationCreateCopy(CTRubyAnnotationRef s) {
    struct ct_ruby *o = (struct ct_ruby *)s;
    if (!o) return NULL;
    struct ct_ruby *r = ruby_new(o->align, o->over, o->factor);
    if (!r) return NULL;
    for (int i = 0; i < kCTRubyPositionCount; i++) r->text[i] = o->text[i] ? CFRetain(o->text[i]) : NULL;
    return (CTRubyAnnotationRef)r;
}
CTRubyAlignment CTRubyAnnotationGetAlignment(CTRubyAnnotationRef s) { return s ? ((struct ct_ruby *)s)->align : kCTRubyAlignmentInvalid; }
CTRubyOverhang CTRubyAnnotationGetOverhang(CTRubyAnnotationRef s) { return s ? ((struct ct_ruby *)s)->over : kCTRubyOverhangInvalid; }
CGFloat CTRubyAnnotationGetSizeFactor(CTRubyAnnotationRef s) { return s ? ((struct ct_ruby *)s)->factor : 0; }
CFStringRef CTRubyAnnotationGetTextForPosition(CTRubyAnnotationRef s, CTRubyPosition p) {
    if (!s || (unsigned)p >= kCTRubyPositionCount) return NULL;
    return ((struct ct_ruby *)s)->text[p];
}
