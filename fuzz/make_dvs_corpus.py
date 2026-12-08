#!/usr/bin/env python3
"""Korpus startowy dla fuzz_dvs: fixture DVSM poprzedzone bajtem trybu hosta (1 = przewijalne, 6 = strumien po 3 bajty)."""
import glob, os, sys

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
for path in glob.glob("tests/data/dvsm*.dvs"):
    data = open(path, "rb").read()[:6000]
    for mode in (1, 6):
        open(os.path.join(out, "%s.%d" % (os.path.basename(path), mode)), "wb").write(bytes([mode]) + data)
