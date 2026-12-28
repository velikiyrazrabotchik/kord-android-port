#!/usr/bin/env python3
"""Patch an apktool-decoded Kord APK for flat Android (phone) launch.

Usage: python patch_decoded.py <decoded_dir> [--keep-xr]

Edits:
  * AndroidManifest.xml: removes Quest-only uses-feature/category/meta-data
  * assets/bin/Data/boot.config: disables Unity XR pre-init and xr-* flags
Also copies the original files to *.orig for diffing.
"""
import os
import re
import shutil
import sys


def sub_once(text: str, pattern: str, repl: str, what: str) -> str:
    new, n = re.subn(pattern, repl, text, flags=re.S)
    print(f"  {what}: {n} replacement(s)")
    return new


def patch_manifest(path: str) -> None:
    text = open(path, "r", encoding="utf-8").read()
    orig = text

    # 1. Quest-only required hardware / intent category / meta-data
    text = sub_once(
        text,
        r"<uses-feature\b[^>]*android:name=\"android\.hardware\.vr\.headtracking\"[^>]*/>\s*",
        "",
        "remove vr.headtracking feature",
    )
    text = sub_once(
        text,
        r"<category\b[^>]*android:name=\"com\.oculus\.intent\.category\.VR\"[^>]*/>\s*",
        "",
        "remove Oculus VR category",
    )
    for name in (
        "com.samsung.android.vr.application.mode",
        "com.oculus.vr.focusaware",
        "com.oculus.supportedDevices",
    ):
        text = sub_once(
            text,
            r"<meta-data\b[^>]*android:name=\"" + re.escape(name) + r"\"[^>]*/>\s*",
            "",
            f"remove meta-data {name}",
        )

    # 2. Touchscreen is optional (it already is false, but be explicit).
    def fix_touch(m):
        tag = m.group(0)
        if 'android:name="android.hardware.touchscreen"' in tag:
            tag = re.sub(r'android:required="[^"]*"', 'android:required="false"', tag)
        return tag

    text = re.sub(r"<uses-feature\b[^>]*/>", fix_touch, text)

    if text == orig:
        raise SystemExit("ERROR: manifest was not changed")
    if "vr.headtracking" in text or "com.oculus.intent.category.VR" in text:
        raise SystemExit("ERROR: manifest still contains Quest-only markers")
    shutil.copy2(path, path + ".orig")
    open(path, "w", encoding="utf-8", newline="\n").write(text)
    print("  manifest patched")


def patch_boot_config(path: str, keep_xr: bool) -> None:
    if not os.path.exists(path):
        print("  boot.config not found at", path)
        return
    lines = open(path, "r", encoding="utf-8").read().splitlines()
    if keep_xr:
        print("  --keep-xr: boot.config left unchanged")
        return
    keep = []
    for line in lines:
        key = line.split("=", 1)[0].strip()
        if key == "xrsdk-pre-init-library" or key.startswith("xr-") or key.startswith("xrsdk-"):
            print("  drop boot.config:", line)
            continue
        keep.append(line)
    shutil.copy2(path, path + ".orig")
    open(path, "w", encoding="utf-8", newline="\n").write("\n".join(keep) + "\n")
    print("  boot.config patched ->", keep)


def main() -> None:
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    root = sys.argv[1]
    keep_xr = "--keep-xr" in sys.argv
    print("Patching", root)
    patch_manifest(os.path.join(root, "AndroidManifest.xml"))
    patch_boot_config(os.path.join(root, "assets", "bin", "Data", "boot.config"), keep_xr)


if __name__ == "__main__":
    main()
