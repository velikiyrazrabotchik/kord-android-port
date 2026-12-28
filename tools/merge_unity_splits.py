#!/usr/bin/env python3
"""Merge Unity `*.splitN` files from an extracted APK into normal files.

Usage: python merge_unity_splits.py <apk_extracted>/assets/bin/Data <out_dir>
Works on all directories, copies non-split files as-is.
"""
import os
import re
import shutil
import sys


def merge(src: str, dst: str) -> None:
    os.makedirs(dst, exist_ok=True)
    groups = {}
    for root, _dirs, files in os.walk(src):
        rel = os.path.relpath(root, src)
        outdir = os.path.join(dst, rel)
        os.makedirs(outdir, exist_ok=True)
        for name in files:
            m = re.match(r"^(.*)\.split(\d+)$", name)
            if m:
                key = os.path.join(rel, m.group(1))
                groups.setdefault(key, []).append((int(m.group(2)), os.path.join(root, name)))
            else:
                shutil.copy2(os.path.join(root, name), os.path.join(outdir, name))
    for key, parts in sorted(groups.items()):
        parts.sort()
        out = os.path.join(dst, key)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        with open(out, "wb") as w:
            for _idx, path in parts:
                with open(path, "rb") as r:
                    shutil.copyfileobj(r, w)
        print(f"{key}: {len(parts)} parts -> {os.path.getsize(out)} bytes")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(2)
    merge(sys.argv[1], sys.argv[2])
