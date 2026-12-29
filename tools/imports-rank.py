#!/usr/bin/env python3
"""macOS only: how many programs and frameworks of this Mac import each CoreText symbol (functions and constants).
usage: imports-rank.py [extra program ...] > imports-rank.tsv
columns: name, programs (apps) that import it, frameworks that import it.  BSD-2-Clause."""
import collections, glob, os, re, subprocess, sys


def imports(path):
    p = subprocess.run(["dyld_info", "-imports", path], capture_output=True, text=True)
    return set(re.findall(r"\s_(k?CT\w+)\s+(?:\[weak-import\]\s+)?\(from CoreText\)", p.stdout))


programs = sys.argv[1:]
for d in ("/System/Applications", "/System/Applications/Utilities", "/Applications", "/System/Library/CoreServices"):
    for app in glob.glob(d + "/*.app"):
        programs.append(app + "/Contents/MacOS/" + os.path.basename(app)[:-4])
frameworks = []
for d in ("/System/Library/Frameworks", "/System/Library/PrivateFrameworks"):
    for fw in glob.glob(d + "/*.framework"):
        n = os.path.basename(fw)[:-10]
        if n != "CoreText":
            frameworks.append(fw + "/" + n)
count = {"program": collections.Counter(), "framework": collections.Counter()}
seen = {"program": 0, "framework": 0}
for kind, paths in (("program", programs), ("framework", frameworks)):
    for path in paths:
        got = imports(path)
        if got:
            seen[kind] += 1
        count[kind].update(got)
names = set(count["program"]) | set(count["framework"])
print("# CoreText symbols imported: %d; programs that import CoreText %d, frameworks %d" % (len(names), seen["program"], seen["framework"]))
for n in sorted(names, key=lambda n: (-count["program"][n], -count["framework"][n], n)):
    print("%s\t%d\t%d" % (n, count["program"][n], count["framework"][n]))
