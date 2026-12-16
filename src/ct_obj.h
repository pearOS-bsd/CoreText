/* CF object registration for CoreText data types (the CF runtime SPI, declared with its real layout, LP64).  BSD-2-Clause. */
#ifndef CT_OBJ_H
#define CT_OBJ_H
#include <CoreFoundation/CoreFoundation.h>
typedef struct { uintptr_t _cfisa; uint8_t _cfinfo[4]; uint32_t _rc; } ct_cfbase;
typedef struct {
    CFIndex version; const char *className; void (*init)(CFTypeRef); CFTypeRef (*copy)(CFAllocatorRef, CFTypeRef);
    void (*finalize)(CFTypeRef); Boolean (*equal)(CFTypeRef, CFTypeRef); CFHashCode (*hash)(CFTypeRef);
    CFStringRef (*copyFormattingDesc)(CFTypeRef, CFDictionaryRef); CFStringRef (*copyDebugDesc)(CFTypeRef);
    void (*reclaim)(CFTypeRef); uint32_t (*refcount)(intptr_t op, CFTypeRef cf);
} ct_cfclass;
extern CFTypeID ct_cf_register(const ct_cfclass *) __asm__("_CFRuntimeRegisterClass");
extern CFTypeRef ct_cf_create(CFAllocatorRef, CFTypeID, CFIndex, unsigned char *) __asm__("_CFRuntimeCreateInstance");
#endif
