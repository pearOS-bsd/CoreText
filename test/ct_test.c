/* Same program against Apple's CoreText and against ours: CTParagraphStyle probes.  Prints hex dumps; a diff is the result. */
#include <CoreText/CoreText.h>
#include <stdio.h>
#include <string.h>
static void line(const char *tag, CTParagraphStyleRef s) {
    static const int sz[] = {1, 8, 8, 8, 8, 8, 1, 8, 8, 8, 8, 8, 8, 1, 8, 8, 8, 8};
    for (int sp = -1; sp <= 19; sp++) {
        for (int k = 0; k < 7; k++) {
            size_t want = sp >= 0 && sp < 18 ? (size_t)sz[sp] : 8, tries[7] = {0, 1, 2, 4, 8, 16, want};
            unsigned char buf[32]; memset(buf, 0xAA, sizeof buf);
            bool r = CTParagraphStyleGetValueForSpecifier(s, (CTParagraphStyleSpecifier)sp, tries[k], buf);
            printf("%s.s%d.n%zu %d ", tag, sp, tries[k], r);
            for (int i = 0; i < 18; i++) printf("%02x", buf[i]);
            printf("\n");
        }
    }
}
int main(void) {
    printf("typeid-consistent %d\n", CTParagraphStyleGetTypeID() == CFGetTypeID(CTParagraphStyleCreate(NULL, 0)));
    CTParagraphStyleRef d = CTParagraphStyleCreate(NULL, 0); line("def", d);
    uint8_t al = kCTTextAlignmentCenter, lb = kCTLineBreakByTruncatingTail; int8_t wd = kCTWritingDirectionRightToLeft;
    CGFloat fl = 12.5, hi = 3, ti = -4, di = 28, lm = 1.5, mx = 30, mn = 9, ls = 2, ps = 6, pb = 7, ma = 11, mi = 4, sa = 0.5;
    uint32_t bo = 0x5; unsigned long bo8 = 0x5;
    CTParagraphStyleSetting all[] = {
        {kCTParagraphStyleSpecifierAlignment, 1, &al}, {kCTParagraphStyleSpecifierFirstLineHeadIndent, 8, &fl}, {kCTParagraphStyleSpecifierHeadIndent, 8, &hi},
        {kCTParagraphStyleSpecifierTailIndent, 8, &ti}, {kCTParagraphStyleSpecifierDefaultTabInterval, 8, &di}, {kCTParagraphStyleSpecifierLineBreakMode, 1, &lb},
        {kCTParagraphStyleSpecifierLineHeightMultiple, 8, &lm}, {kCTParagraphStyleSpecifierMaximumLineHeight, 8, &mx}, {kCTParagraphStyleSpecifierMinimumLineHeight, 8, &mn},
        {kCTParagraphStyleSpecifierLineSpacing, 8, &ls}, {kCTParagraphStyleSpecifierParagraphSpacing, 8, &ps}, {kCTParagraphStyleSpecifierParagraphSpacingBefore, 8, &pb},
        {kCTParagraphStyleSpecifierBaseWritingDirection, 1, &wd}, {kCTParagraphStyleSpecifierMaximumLineSpacing, 8, &ma}, {kCTParagraphStyleSpecifierMinimumLineSpacing, 8, &mi},
        {kCTParagraphStyleSpecifierLineSpacingAdjustment, 8, &sa}, {kCTParagraphStyleSpecifierLineBoundsOptions, 8, &bo8},
    };
    CTParagraphStyleRef a = CTParagraphStyleCreate(all, sizeof all / sizeof *all); line("all", a);
    /* one setting at a time, to see which others change */
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
        CTParagraphStyleRef o = CTParagraphStyleCreate(&all[i], 1); char t[32]; sprintf(t, "one%zu", i); line(t, o); CFRelease(o);
    }
    /* wrong sizes, unknown specs, null value, duplicates */
    CTParagraphStyleSetting bad[] = {{kCTParagraphStyleSpecifierAlignment, 2, &al}, {kCTParagraphStyleSpecifierHeadIndent, 4, &bo}, {(CTParagraphStyleSpecifier)99, 8, &fl},
                                     {kCTParagraphStyleSpecifierTailIndent, 8, NULL}, {kCTParagraphStyleSpecifierLineBoundsOptions, 4, &bo}, {kCTParagraphStyleSpecifierLineBoundsOptions, 8, &bo8}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) { CTParagraphStyleRef o = CTParagraphStyleCreate(&bad[i], 1); char t[32]; sprintf(t, "bad%zu", i); printf("%s.created %d\n", t, o != NULL); if (o) { line(t, o); CFRelease(o); } }
    uint8_t al2 = kCTTextAlignmentRight; CTParagraphStyleSetting dup[] = {{kCTParagraphStyleSpecifierAlignment, 1, &al}, {kCTParagraphStyleSpecifierAlignment, 1, &al2}};
    CTParagraphStyleRef du = CTParagraphStyleCreate(dup, 2); line("dup", du);
    CTParagraphStyleRef cp = CTParagraphStyleCreateCopy(a); line("copy", cp);
    printf("equal.copy %d equal.def %d equal.defdef %d hash.copy %d\n", CFEqual(a, cp), CFEqual(a, d), CFEqual(d, CTParagraphStyleCreate(NULL, 0)), CFHash(a) == CFHash(cp));
    printf("ret.copy %ld ret.a %ld\n", (long)CFGetRetainCount(cp), (long)CFGetRetainCount(a));
    /* tab stops */
    CTTextTabRef t1 = CTTextTabCreate(kCTTextAlignmentLeft, 50, NULL), t2 = CTTextTabCreate(kCTTextAlignmentRight, 120.5, NULL);
    const void *tv[2] = {t1, t2}; CFArrayRef ta = CFArrayCreate(NULL, tv, 2, &kCFTypeArrayCallBacks);
    CTParagraphStyleSetting tabs[] = {{kCTParagraphStyleSpecifierTabStops, sizeof ta, &ta}};
    CTParagraphStyleRef tp = CTParagraphStyleCreate(tabs, 1);
    CFArrayRef got = NULL; bool r = CTParagraphStyleGetValueForSpecifier(tp, kCTParagraphStyleSpecifierTabStops, sizeof got, &got);
    printf("tabs.get %d count %ld same %d\n", r, got ? (long)CFArrayGetCount(got) : -1L, got == ta);
    for (long i = 0; got && i < CFArrayGetCount(got); i++) { CTTextTabRef tt = (CTTextTabRef)CFArrayGetValueAtIndex(got, i); printf("tab%ld %d %a opts %d\n", i, CTTextTabGetAlignment(tt), CTTextTabGetLocation(tt), CTTextTabGetOptions(tt) != NULL); }
    printf("tabs.def %d\n", CTParagraphStyleGetValueForSpecifier(d, kCTParagraphStyleSpecifierTabStops, sizeof got, &got));
    printf("tabtype %d tabeq %d\n", CFGetTypeID(t1) == CTTextTabGetTypeID(), CFEqual(t1, CTTextTabCreate(kCTTextAlignmentLeft, 50, NULL)));
    return 0;
}
