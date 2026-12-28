#!/usr/bin/env python3
"""Patch the original Kord APK in-place (as a new file) for flat Android launch.

Usage:
  python patch_apk_raw.py KORD_ORIGINAL.apk Kord-Flat-unsigned.apk [--keep-xr]

Unlike apktool, this only replaces binary AndroidManifest.xml and boot.config,
copying every other entry untouched. This avoids apktool/aapt2 failing on the
game's mipmap resources. Sign the resulting APK with apksigner afterwards.
"""
import os
import sys
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from axml_patch import patch_manifest  # noqa: E402


def patch_boot_config(data: bytes, keep_xr: bool):
    text = data.decode("utf-8")
    if keep_xr:
        return data, []
    kept, dropped = [], []
    for line in text.splitlines():
        key = line.split("=", 1)[0].strip()
        if key == "xrsdk-pre-init-library" or key.startswith("xr-") or key.startswith("xrsdk-"):
            dropped.append(line)
        else:
            kept.append(line)
    new_text = "\n".join(kept) + "\n"
    return new_text.encode("utf-8"), dropped


def main() -> None:
    if len(sys.argv) < 3:
        print(__doc__)
        raise SystemExit(2)
    src, dst = sys.argv[1], sys.argv[2]
    keep_xr = "--keep-xr" in sys.argv
    if os.path.abspath(src) == os.path.abspath(dst):
        raise SystemExit("source and destination must differ")

    with zipfile.ZipFile(src, "r") as zin:
        manifest = zin.read("AndroidManifest.xml")
        new_manifest = patch_manifest(manifest, verbose=True)
        boot_name = "assets/bin/Data/boot.config"
        boot = zin.read(boot_name)
        new_boot, dropped = patch_boot_config(boot, keep_xr)
        print("boot.config dropped:", dropped)
        print("new boot.config:\n" + new_boot.decode("utf-8"))

        with zipfile.ZipFile(dst, "w") as zout:
            for info in zin.infolist():
                name = info.filename
                new_info = zipfile.ZipInfo(name, date_time=info.date_time)
                new_info.external_attr = info.external_attr
                new_info.internal_attr = info.internal_attr
                new_info.create_system = info.create_system
                new_info.compress_type = info.compress_type
                if name == "AndroidManifest.xml":
                    zout.writestr(new_info, new_manifest)
                    print("replaced", name)
                elif name == boot_name:
                    zout.writestr(new_info, new_boot)
                    print("replaced", name)
                else:
                    # stream-copy every other entry
                    with zin.open(info, "r") as r, zout.open(new_info, "w") as w:
                        while True:
                            buf = r.read(1024 * 1024)
                            if not buf:
                                break
                            w.write(buf)
    print("wrote", dst, os.path.getsize(dst), "bytes")


if __name__ == "__main__":
    main()
