# CoreText slice (data objects: paragraph styles, tabs).  Needs CoreFoundation and the CoreText headers (macOS runner, later pearOS).  BSD-2-Clause.
CC ?= cc
CFLAGS ?= -O1 -g -std=gnu11 -Wall -Wextra
OUT = build
SRC = src/CTParagraphStyle.c src/CTRuns.c
$(OUT)/test_apple: test/ct_test.c
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) test/ct_test.c -framework CoreText -framework CoreFoundation -framework CoreGraphics -o $@
# ours: the test linked with our objects first; CoreText itself is not linked (its headers only)
$(OUT)/test_ours: test/ct_test.c $(SRC) src/ct_obj.h
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Isrc test/ct_test.c $(SRC) -framework CoreFoundation -framework CoreGraphics -o $@
