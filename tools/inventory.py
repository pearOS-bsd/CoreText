#!/usr/bin/env python3
"""macOS only.  Inventory of the public CoreText API: every function declared in the SDK headers, whether Apple's
library exports it (dlsym), and how often the pearOS sources call it (usage.txt, made by tools/usage.sh).
Writes inventory.txt on stdout.  BSD-2-Clause."""
import re, subprocess, glob, ctypes, sys, collections
sdk = subprocess.check_output(["xcrun", "--show-sdk-path"], text=True).strip()
hdr = sdk + "/System/Library/Frameworks/CoreText.framework/Headers"
lib = ctypes.CDLL("/System/Library/Frameworks/CoreText.framework/CoreText")
usage = {}
try:
    for ln in open(sys.argv[1]):
        n, name = ln.split()
        usage[name] = int(n)
except (IndexError, FileNotFoundError):
    pass
tot = exp = 0
for f in sorted(glob.glob(hdr + "/*.h")):
    t = re.sub(r"/\*.*?\*/", "", open(f, errors="replace").read(), flags=re.S)
    names = sorted(set(re.findall(r"\b(CT[A-Za-z0-9]+)\s*\([^;{]*\)[^;{]*;", t)))
    names = [n for n in names if not n.endswith("Callback") and hasattr(lib, n)]
    if not names: continue
    used = [n for n in names if usage.get(n)]
    tot += len(names)
    print("%-32s exported functions %3d  used by pearOS sources %3d" % (f.split("/")[-1], len(names), len(used)))
    for n in used: print("    %-48s %d" % (n, usage[n]))
print("TOTAL exported public CoreText functions: %d; implemented by pearOS: 0" % tot)
