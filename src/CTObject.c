/* CoreFoundation object classes of CoreText.  BSD-2-Clause. */
#include "ct_int.h"
#include <dlfcn.h>

typedef struct {
    CFIndex version; const char *className; void (*init)(CFTypeRef); CFTypeRef (*copy)(CFAllocatorRef, CFTypeRef);
    void (*finalize)(CFTypeRef); Boolean (*equal)(CFTypeRef, CFTypeRef); CFHashCode (*hash)(CFTypeRef);
    CFStringRef (*copyFormattingDesc)(CFTypeRef, CFDictionaryRef); CFStringRef (*copyDebugDesc)(CFTypeRef);
    void (*reclaim)(CFTypeRef); uint32_t (*refcount)(intptr_t op, CFTypeRef cf);
} ct_cfclass;
extern CFTypeID ct_cf_register(const ct_cfclass *) __asm__("__CFRuntimeRegisterClass");
extern CFTypeRef ct_cf_create(CFAllocatorRef, CFTypeID, CFIndex, unsigned char *) __asm__("__CFRuntimeCreateInstance");

#define FIN(n, f) static void n(CFTypeRef o) { f((void *)o); }
FIN(fin_font, ct_font_fin) FIN(fin_desc, ct_desc_fin) FIN(fin_coll, ct_collection_fin) FIN(fin_ps, ct_pstyle_fin) FIN(fin_line, ct_line_fin)
FIN(fin_run, ct_run_fin) FIN(fin_tset, ct_typesetter_fin) FIN(fin_fset, ct_framesetter_fin) FIN(fin_frame, ct_frame_fin) FIN(fin_deleg, ct_rundelegate_fin) FIN(fin_tab, ct_texttab_fin) FIN(fin_glyph, ct_glyphinfo_fin)

static const ct_cfclass classes[CT_CLASSES] = {
    [CT_FONT] = { .className = "CTFont", .finalize = fin_font, .equal = ct_font_equal, .hash = ct_font_hash },
    [CT_DESC] = { .className = "CTFontDescriptor", .finalize = fin_desc, .equal = ct_desc_equal },
    [CT_COLLECTION] = { .className = "CTFontCollection", .finalize = fin_coll },
    [CT_PSTYLE] = { .className = "CTParagraphStyle", .finalize = fin_ps, .equal = ct_pstyle_equal },
    [CT_LINE] = { .className = "CTLine", .finalize = fin_line },
    [CT_RUN] = { .className = "CTRun", .finalize = fin_run },
    [CT_TYPESETTER] = { .className = "CTTypesetter", .finalize = fin_tset },
    [CT_FRAMESETTER] = { .className = "CTFramesetter", .finalize = fin_fset },
    [CT_FRAME] = { .className = "CTFrame", .finalize = fin_frame },
    [CT_RUNDELEGATE] = { .className = "CTRunDelegate", .finalize = fin_deleg },
    [CT_TEXTTAB] = { .className = "CTTextTab", .finalize = fin_tab },
    [CT_GLYPHINFO] = { .className = "CTGlyphInfo", .finalize = fin_glyph },
};
static CFTypeID ids[CT_CLASSES];
static pthread_once_t once = PTHREAD_ONCE_INIT;
/* Fonts and descriptors are toll-free bridged to the classes of UIFoundation when a process has them
 * (NSFont is a CTFont): CoreText of macOS 26.7.2 does this the first time the type id is asked for. */
static void bridge(CFTypeID id, const char *name)
{
    void *(*look)(const char *) = (void *(*)(const char *))dlsym(RTLD_DEFAULT, "objc_lookUpClass");
    void (*join)(CFTypeID, const char *) = (void (*)(CFTypeID, const char *))dlsym(RTLD_DEFAULT, "_CFRuntimeBridgeClasses");
    if (look && join && look(name)) join(id, name);
}
static void reg(void)
{
    for (int i = 0; i < CT_CLASSES; i++) ids[i] = ct_cf_register(&classes[i]);
    bridge(ids[CT_FONT], "NSCTFont");
    bridge(ids[CT_DESC], "NSCTFontDescriptor");
}

CFTypeID ct_typeid(int cls) { pthread_once(&once, reg); return ids[cls]; }
void *ct_new(int cls, size_t size)
{
    void *o = (void *)ct_cf_create(kCFAllocatorDefault, ct_typeid(cls), (CFIndex)(size - sizeof(ct_cfbase)), NULL);
    if (o) memset((char *)o + sizeof(ct_cfbase), 0, size - sizeof(ct_cfbase));
    return o;
}
