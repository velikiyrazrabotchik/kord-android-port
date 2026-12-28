#!/usr/bin/env python3
"""Scan printable ASCII strings in global-metadata.dat (works even with encrypted header).

Usage: python scan_metadata_strings.py <global-metadata.dat> [keyword ...]
"""
import re
import sys


def main() -> None:
    path = sys.argv[1]
    keys = [k.lower() for k in sys.argv[2:]]
    data = open(path, "rb").read()
    strings = [s.decode("ascii", "ignore") for s in re.findall(rb"[ -~]{4,}", data)]
    print(f"size={len(data)} ascii_strings={len(strings)}")
    if not keys:
        keys = ["desktop", "touch", "keyboard", "mouse", "gamepad", "camera", "player", "menu", "xr", "vr"]
    for key in keys:
        matches = sorted({s for s in strings if key in s.lower()})
        print(f"\n--- {key} ({len(matches)}) ---")
        for s in matches[:120]:
            print(s)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    main()
