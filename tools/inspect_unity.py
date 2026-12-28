#!/usr/bin/env python3
"""Inspect Unity merged data with UnityPy.

Usage:
  python inspect_unity.py <merged_data_dir> info
  python inspect_unity.py <merged_data_dir> scene <levelN>
"""
import sys
from collections import Counter

import UnityPy


def info(base: str) -> None:
    env = UnityPy.load(base + "/globalgamemanagers")
    for o in env.objects:
        if o.type.name == "BuildSettings":
            d = o.read()
            print("scenes:", d.scenes)
        elif o.type.name == "PlayerSettings":
            d = o.read()
            for attr in [
                "productName", "companyName", "bundleVersion",
                "AndroidBundleVersionCode", "applicationIdentifier",
                "defaultScreenWidth", "defaultScreenHeight",
                "defaultScreenOrientation", "activeInputHandler",
            ]:
                try:
                    print(attr, "=", getattr(d, attr))
                except Exception:
                    pass


def scene(base: str, level: str) -> None:
    env = UnityPy.load(f"{base}/{level}")
    print(Counter(o.type.name for o in env.objects))
    for o in env.objects:
        if o.type.name == "GameObject":
            raw = o.get_raw_data()
            # Unity 2022 GameObject: vector<ComponentPair>, uint layer, string name
            import struct
            cnt = struct.unpack_from("<i", raw, 0)[0]
            pos = 4 + cnt * 12 + 4
            n = struct.unpack_from("<i", raw, pos)[0]
            print("GO", raw[pos + 4:pos + 4 + n].decode("utf-8", "replace"))


if __name__ == "__main__":
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(2)
    base, cmd = sys.argv[1], sys.argv[2]
    if cmd == "info":
        info(base)
    elif cmd == "scene":
        scene(base, sys.argv[3])
    else:
        print(__doc__)
        sys.exit(2)
