# CoreText of pearOS.  macOS tools build it (Mach-O).  BSD-2-Clause; upstream/harfbuzz keeps its own licence (MIT).
CC = clang
CXX = clang++
ARCH ?= $(shell uname -m)
MIN ?= 14.0
OUT = build
HB = upstream/harfbuzz/src
COMMON = -arch $(ARCH) -mmacosx-version-min=$(MIN) -O2 -g
CFLAGS = $(COMMON) -std=gnu11 -fblocks -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations -Isrc -I$(HB)
HBFLAGS = $(COMMON) -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -fvisibility=hidden -DHB_NDEBUG
SRC = $(wildcard src/*.c)
OBJS = $(patsubst src/%.c,$(OUT)/%.o,$(SRC)) $(OUT)/harfbuzz.o
LIBS = -framework CoreFoundation -framework CoreGraphics -licucore -lc++

all: $(OUT)/libpearCT.a $(OUT)/CoreText.framework

$(OUT)/%.o: src/%.c src/ct_int.h src/ct_icu.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -c $< -o $@

$(OUT)/harfbuzz.o: $(HB)/harfbuzz.cc
	@mkdir -p $(OUT)
	$(CXX) $(HBFLAGS) -c $< -o $@

$(OUT)/libpearCT.a: $(OBJS)
	ar rcs $@ $(OBJS)

# the framework under Apple's install name; nothing installs it yet
$(OUT)/CoreText.framework: $(OBJS)
	mkdir -p $@/Versions/A
	$(CC) $(COMMON) -dynamiclib -Wl,-exported_symbol,_CT* -Wl,-exported_symbol,_kCT* -install_name /System/Library/Frameworks/CoreText.framework/Versions/A/CoreText \
	  -compatibility_version 1.0.0 -current_version 900.0.0 $(OBJS) $(LIBS) -o $@/Versions/A/CoreText
	ln -sfh A $@/Versions/Current
	ln -sfh Versions/Current/CoreText $@/CoreText

$(OUT)/test_apple: test/ct_test.c
	@mkdir -p $(OUT)
	$(CC) $(COMMON) -std=gnu11 test/ct_test.c -framework CoreText -framework CoreFoundation -framework CoreGraphics -o $@

$(OUT)/test_ours: test/ct_test.c $(OUT)/libpearCT.a
	$(CC) $(COMMON) -std=gnu11 -DOURS test/ct_test.c $(OUT)/libpearCT.a $(LIBS) -o $@

clean:
	rm -rf $(OUT)
