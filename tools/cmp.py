#!/usr/bin/env python3
"""Compare the two outputs of test/ct_test.c line by line.  usage: cmp.py apple.txt ours.txt [name] [--show N] [--tol T]
Lines are aligned by difflib; numbers may differ by T (default 0.002).  The counts are printed; with --min P the exit
status is 1 when fewer than P percent of the lines are equal.
BSD-2-Clause."""
import difflib, re, sys

args = sys.argv[1:]
show, tol, floor = 0, 0.002, 0
if "--min" in args:
    i = args.index("--min"); floor = float(args[i + 1]); del args[i:i + 2]
if "--show" in args:
    i = args.index("--show"); show = int(args[i + 1]); del args[i:i + 2]
if "--tol" in args:
    i = args.index("--tol"); tol = float(args[i + 1]); del args[i:i + 2]
num = re.compile(r"-?\d+\.\d+")


def load(p):
    return open(p, errors="replace").read().splitlines()


def key(l):
    return num.sub("#", l)


def close(a, b):
    return all(abs(float(x) - float(y)) <= tol for x, y in zip(num.findall(a), num.findall(b)))


a, b = load(args[0]), load(args[1])
sm = difflib.SequenceMatcher(None, [key(l) for l in a], [key(l) for l in b], autojunk=False)
same = 0
diffs = []
for tag, i1, i2, j1, j2 in sm.get_opcodes():
    if tag == "equal":
        for x, y in zip(a[i1:i2], b[j1:j2]):
            if close(x, y):
                same += 1
            else:
                diffs.append((i1, x, y))
    else:
        for k in range(max(i2 - i1, j2 - j1)):
            diffs.append((i1, a[i1 + k] if i1 + k < i2 else "-", b[j1 + k] if j1 + k < j2 else "-"))
total = max(len(a), len(b))
print("%s: %d/%d lines equal" % (args[2] if len(args) > 2 else args[0], same, total))
for i, x, y in diffs[:show]:
    head = next((a[k] for k in range(min(i, len(a) - 1), -1, -1) if a[k].startswith("##")), "")
    print("  [%s] apple: %s\n  [%s]  ours: %s" % (head[3:], x, " " * len(head[3:]), y))
sys.exit(1 if 100 * same < floor * total else 0)
