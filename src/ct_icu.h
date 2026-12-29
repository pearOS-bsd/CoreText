/* The few functions of ICU (libicucore) used here; the SDK does not ship these headers.  Declarations follow ICU's
 * public C API (unicode/ubidi.h, unicode/ubrk.h). */
#ifndef CT_ICU_H
#define CT_ICU_H
#include <stdint.h>
typedef struct UBiDi UBiDi;
typedef struct UBreakIterator UBreakIterator;
UBiDi *ubidi_open(void);
void ubidi_close(UBiDi *);
void ubidi_setPara(UBiDi *, const uint16_t *text, int32_t length, uint8_t paraLevel, uint8_t *embeddingLevels, int *status);
const uint8_t *ubidi_getLevels(UBiDi *, int *status);
uint8_t ubidi_getParaLevel(const UBiDi *);
UBreakIterator *ubrk_open(int type, const char *locale, const uint16_t *text, int32_t length, int *status);
void ubrk_close(UBreakIterator *);
int32_t ubrk_preceding(UBreakIterator *, int32_t offset);
int32_t ubrk_following(UBreakIterator *, int32_t offset);
int8_t ubrk_isBoundary(UBreakIterator *, int32_t offset);
enum { CT_UBRK_CHARACTER = 0, CT_UBRK_WORD = 1, CT_UBRK_LINE = 2 };
enum { CT_UBIDI_DEFAULT_LTR = 0xfe };
#endif
