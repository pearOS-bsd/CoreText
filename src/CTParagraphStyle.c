/* CTParagraphStyle and CTTextTab.  BSD-2-Clause.  Data objects only: no fonts needed.  Behaviour measured against Apple's
 * (test/ct_test.c).  Built against the public CoreText headers; the symbols are ours. */
#include <CoreText/CoreText.h>
#include <string.h>
#include "ct_obj.h"

#define NSPEC 18
/* byte size of each specifier's value (CoreText/CTParagraphStyle.h) */
static const int spec_size[NSPEC] = {1, 8, 8, 8, 8, 8, 1, 8, 8, 8, 8, 8, 8, 1, 8, 8, 8, 8};
struct ct_ps { ct_cfbase base; unsigned char set[NSPEC]; unsigned char val[NSPEC][8]; CFArrayRef tabs; };

static CFTypeID ps_id;
static void ps_fin(CFTypeRef o) { struct ct_ps *p = (struct ct_ps *)o; if (p->tabs) CFRelease(p->tabs); }
static Boolean ps_eq(CFTypeRef a, CFTypeRef b) {
    struct ct_ps *x = (struct ct_ps *)a, *y = (struct ct_ps *)b;
    if (!!x->tabs != !!y->tabs || (x->tabs && !CFEqual(x->tabs, y->tabs))) return false;
    for (int i = 0; i < NSPEC; i++) if (i != kCTParagraphStyleSpecifierTabStops && memcmp(x->val[i], y->val[i], 8)) return false;
    return true;
}
static CFHashCode ps_hash(CFTypeRef a) { struct ct_ps *x = (struct ct_ps *)a; CFHashCode h = 0; for (int i = 0; i < NSPEC; i++) for (int j = 0; j < 8; j++) h = h * 31 + x->val[i][j]; return h; }
CFTypeID CTParagraphStyleGetTypeID(void) {
    static ct_cfclass cls;
    if (!ps_id) { cls.className = "CTParagraphStyle"; cls.finalize = ps_fin; cls.equal = ps_eq; cls.hash = ps_hash; ps_id = ct_cf_register(&cls); }
    return ps_id;
}
static void ps_defaults(struct ct_ps *p) {
    memset(p->val, 0, sizeof p->val);
    p->val[kCTParagraphStyleSpecifierAlignment][0] = kCTTextAlignmentNatural;
    p->val[kCTParagraphStyleSpecifierBaseWritingDirection][0] = (unsigned char)(signed char)kCTWritingDirectionNatural;
}
CTParagraphStyleRef CTParagraphStyleCreate(const CTParagraphStyleSetting *settings, CFIndex n) {
    struct ct_ps *p = (struct ct_ps *)ct_cf_create(kCFAllocatorDefault, CTParagraphStyleGetTypeID(), (CFIndex)(sizeof *p - sizeof(ct_cfbase)), NULL);
    if (!p) return NULL;
    ps_defaults(p);
    for (CFIndex i = 0; settings && i < n; i++) {
        int s = (int)settings[i].spec;
        if (s < 0 || s >= NSPEC || !settings[i].value) continue;
        if (settings[i].valueSize != (size_t)spec_size[s]) continue;
        if (s == kCTParagraphStyleSpecifierTabStops) {
            CFArrayRef a = *(CFArrayRef *)settings[i].value;
            if (p->tabs) CFRelease(p->tabs);
            p->tabs = a ? CFArrayCreateCopy(kCFAllocatorDefault, a) : NULL;
        } else memcpy(p->val[s], settings[i].value, (size_t)spec_size[s]);
        p->set[s] = 1;
    }
    return (CTParagraphStyleRef)p;
}
CTParagraphStyleRef CTParagraphStyleCreateCopy(CTParagraphStyleRef s) {
    struct ct_ps *o = (struct ct_ps *)s;
    struct ct_ps *p = (struct ct_ps *)ct_cf_create(kCFAllocatorDefault, CTParagraphStyleGetTypeID(), (CFIndex)(sizeof *p - sizeof(ct_cfbase)), NULL);
    if (!p || !o) return (CTParagraphStyleRef)p;
    memcpy(p->set, o->set, sizeof p->set); memcpy(p->val, o->val, sizeof p->val);
    p->tabs = o->tabs ? CFRetain(o->tabs) : NULL;
    return (CTParagraphStyleRef)p;
}
bool CTParagraphStyleGetValueForSpecifier(CTParagraphStyleRef s, CTParagraphStyleSpecifier spec, size_t size, void *buffer) {
    struct ct_ps *p = (struct ct_ps *)s;
    if (!p || (int)spec < 0 || (int)spec >= NSPEC || !buffer || size != (size_t)spec_size[spec]) return false;
    if (spec == kCTParagraphStyleSpecifierTabStops) { *(CFArrayRef *)buffer = p->tabs; return p->tabs != NULL; }
    memcpy(buffer, p->val[spec], size);
    return true;
}

/* ---- CTTextTab ---- */
struct ct_tab { ct_cfbase base; CTTextAlignment align; CGFloat loc; CFDictionaryRef opts; };
static CFTypeID tab_id;
static void tab_fin(CFTypeRef o) { struct ct_tab *t = (struct ct_tab *)o; if (t->opts) CFRelease(t->opts); }
static Boolean tab_eq(CFTypeRef a, CFTypeRef b) {
    struct ct_tab *x = (struct ct_tab *)a, *y = (struct ct_tab *)b;
    return x->align == y->align && x->loc == y->loc && (x->opts == y->opts || (x->opts && y->opts && CFEqual(x->opts, y->opts)));
}
static CFHashCode tab_hash(CFTypeRef a) { struct ct_tab *x = (struct ct_tab *)a; return (CFHashCode)x->align * 31 + (CFHashCode)x->loc; }
CFTypeID CTTextTabGetTypeID(void) {
    static ct_cfclass cls;
    if (!tab_id) { cls.className = "CTTextTab"; cls.finalize = tab_fin; cls.equal = tab_eq; cls.hash = tab_hash; tab_id = ct_cf_register(&cls); }
    return tab_id;
}
CTTextTabRef CTTextTabCreate(CTTextAlignment align, double location, CFDictionaryRef options) {
    struct ct_tab *t = (struct ct_tab *)ct_cf_create(kCFAllocatorDefault, CTTextTabGetTypeID(), (CFIndex)(sizeof *t - sizeof(ct_cfbase)), NULL);
    if (!t) return NULL;
    t->align = align; t->loc = location; t->opts = options ? CFRetain(options) : NULL;
    return (CTTextTabRef)t;
}
CTTextAlignment CTTextTabGetAlignment(CTTextTabRef t) { return ((struct ct_tab *)t)->align; }
double CTTextTabGetLocation(CTTextTabRef t) { return ((struct ct_tab *)t)->loc; }
CFDictionaryRef CTTextTabGetOptions(CTTextTabRef t) { return ((struct ct_tab *)t)->opts; }
