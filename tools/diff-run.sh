#!/bin/sh
# Build and run the differential test on a Mac: the same program against Apple's CoreText and against ours.
# usage (from the repository root): sh tools/diff-run.sh FONTDIR     (FONTDIR: upstream/ of the pearOS fonts repository)
# Fails when a section has fewer equal lines than tools/floors.txt asks for (percent), or when a line differs from
# Apple's in a way that tools/known-<arch>.txt does not list.
[ $# -eq 1 ] || { echo "usage: $0 FONTDIR"; exit 2; }
O=build/diff
mkdir -p $O
make -j4 build/test_apple build/test_ours build/CoreText.framework > $O/build.log 2>&1 || { grep -E "error|Error" $O/build.log | head -30; exit 1; }
status=0
known=tools/known-$(uname -m).txt
: > $O/known-$(uname -m).txt
while read -r section floor; do
	./build/test_apple "$section" "$1" > $O/apple.$section.txt 2> $O/apple.$section.err || { echo "apple $section failed"; status=1; }
	./build/test_ours "$section" "$1" > $O/ours.$section.txt 2> $O/ours.$section.err || { echo "ours $section failed"; status=1; }
	python3 tools/cmp.py $O/apple.$section.txt $O/ours.$section.txt $section --min "$floor" --write-known $O/known-$(uname -m).txt --known $known || status=1
done < tools/floors.txt
exit $status
