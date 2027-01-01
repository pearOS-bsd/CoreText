/* The Objective-C classes of CoreText that other frameworks of macOS 26.7.2 import.  BSD-2-Clause.
 *
 * CTGlyphStorageInterface is the superclass of UIFoundation's NSATSGlyphStorage: the ivars (names, types, order,
 * size 64) are read from the Mac with the Objective-C runtime, and the methods of the superclass do nothing there
 * either, the subclass overrides them.  The other classes only exist so far: messages they do not answer raise. */
#import <CoreFoundation/CoreFoundation.h>
#import <objc/NSObject.h>
#include <stdint.h>
#include <CoreGraphics/CoreGraphics.h>

typedef struct { long location, length; } pct_range;

@interface CTGlyphStorageInterface : NSObject {
@public
    long _glyphCount;
    unsigned short *_glyphs;
    CGSize *_advances;
    unsigned int *_props;
    long *_stringIndexes;
    long *_absorbedCounts;
    CGPoint *_origins;
}
@end
@interface CTRunMetricsDelegate : NSObject
@end
@implementation CTRunMetricsDelegate
@end

@implementation CTGlyphStorageInterface
- (void)initGlyphStack:(long)n {}
- (const void *)createCopy:(pct_range)range { return NULL; }
- (void)disposeGlyphStack {}
- (void)getCustomAdvance:(CGSize *)advance forIndex:(long)i {}
- (void)insertGlyphs:(pct_range)range {}
- (void)moveGlyphsTo:(long)to from:(pct_range)range {}
- (void)popGlyph:(long)i {}
- (void)pushGlyph:(long)i {}
- (void)setAbsorbedCount:(long)count forIndex:(long)i {}
- (void)setAdvance:(CGSize)advance forIndex:(long)i {}
- (void)setGlyphID:(unsigned short)glyph forIndex:(long)i {}
- (void)setProps:(unsigned int)props forIndex:(long)i {}
- (void)setStringIndex:(long)index forIndex:(long)i {}
- (void)swapGlyph:(long)i withIndex:(long)j {}
@end

#define PLAIN(name, super) @interface name : super @end @implementation name @end
PLAIN(CTAdaptiveImageGlyph, NSObject)
PLAIN(CTEmojiImageAsset, NSObject)
PLAIN(CTEmojiImageStrike, NSObject)
PLAIN(NSFontCollection, NSObject)
PLAIN(NSMutableFontCollection, NSFontCollection)
PLAIN(NSTextEncapsulation, NSObject)
