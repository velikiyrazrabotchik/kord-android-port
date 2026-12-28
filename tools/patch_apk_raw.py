#!/usr/bin/env python3
"""Patch the original Kord APK (as a new file) for flat Android launch.

Usage:
  python patch_apk_raw.py KORD_ORIGINAL.apk Kord-Flat-unsigned.apk [--keep-xr] [--keep-xr-settings]

Unlike apktool, this only replaces:
  * binary AndroidManifest.xml (VR-only declarations removed)
  * assets/bin/Data/boot.config (Unity XR pre-init keys removed)
  * assets/bin/Data/globalgamemanagers.assets[.splitN] (XRGeneralSettings:
    XR initialization disabled and OculusLoader removed from the loader list)

and copies every other entry untouched. Sign the resulting APK with apksigner.
"""
import os
import struct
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


def patch_xr_settings(merged: bytes) -> bytes:
    """Disable XR init in XRGeneralSettings + remove OculusLoader from XRManagerSettings.

    Both objects live in globalgamemanagers.assets and are serialized as:
      [MonoBehaviour header 0x1c][string name][payload]
    XRGeneralSettings("Android Settings") payload:
      +0x00 PPtr m_LoaderManagerInstance (fileID int32, pathID int64)
      +0x0c bool m_InitOnStartup (+padding)
    XRManagerSettings("Android Providers") payload:
      +0x00..0x0b three bool/flags.
      +0x0c uint count of m_Loaders, followed by PPtr entries
    """
    out = bytearray(merged)
    changed = 0

    name = b"Android Settings"
    idx = out.find(name)
    if idx < 0:
        raise SystemExit("ERROR: XRGeneralSettings object ('Android Settings') not found")
    start = idx - 0x20
    if out[start + 0x1c:start + 0x20] != struct.pack("<i", len(name)):
        raise SystemExit("ERROR: unexpected XRGeneralSettings layout (name length mismatch)")
    payload = start + 0x20 + len(name)  # 0x34 for 16-byte name (aligned to 4)
    print(f"  XRGeneralSettings object at {start:#x}, payload {payload:#x}: "
          f"m_InitOnStartup={out[payload + 0x0c]}, loaderManager={struct.unpack_from('<q', out, payload + 4)[0]}")
    # Clear m_LoaderManagerInstance (fileID+pathID = 12 bytes) and m_InitOnStartup (4 bytes incl. padding)
    out[payload:payload + 0x10] = b"\x00" * 0x10
    changed += 1

    name = b"Android Providers"
    idx = out.find(name)
    if idx < 0:
        raise SystemExit("ERROR: XRManagerSettings object ('Android Providers') not found")
    start = idx - 0x20
    if out[start + 0x1c:start + 0x20] != struct.pack("<i", len(name)):
        raise SystemExit("ERROR: unexpected XRManagerSettings layout (name length mismatch)")
    # 17-byte name => payload starts at 0x20 + align4(17) = 0x34
    payload = start + 0x20 + ((len(name) + 3) & ~3)
    count = struct.unpack_from("<I", out, payload + 0x0c)[0]
    print(f"  XRManagerSettings object at {start:#x}, payload {payload:#x}: m_Loaders.count={count}")
    if count > 64:
        raise SystemExit("ERROR: implausible XRManagerSettings.m_Loaders count")
    # Zero the loader count and up to 8 PPtr entries (12 bytes each) to be safe.
    end = payload + 0x0c + 4 + 12 * max(count, 1)
    out[payload + 0x0c:end] = b"\x00" * (end - (payload + 0x0c))
    changed += 1
    if changed != 2:
        raise SystemExit("ERROR: XR settings patch incomplete")
    return bytes(out)


def main() -> None:
    if len(sys.argv) < 3:
        print(__doc__)
        raise SystemExit(2)
    src, dst = sys.argv[1], sys.argv[2]
    args = sys.argv[3:]
    keep_xr = "--keep-xr" in args
    keep_xr_settings = "--keep-xr-settings" in args

    def get_opt(flag: str):
        if flag in args:
            idx = args.index(flag)
            if idx + 1 >= len(args):
                raise SystemExit(f"ERROR: {flag} requires a value")
            return args[idx + 1]
        return None

    classes2_path = get_opt("--classes2")
    native_lib_path = get_opt("--native-lib")
    activity_name = get_opt("--activity") or "com.pangames.kord.KordFlatActivity"

    if os.path.abspath(src) == os.path.abspath(dst):
        raise SystemExit("source and destination must differ")

    replace_strings = None
    if classes2_path:
        replace_strings = {"com.unity3d.player.UnityPlayerActivity": activity_name}

    with zipfile.ZipFile(src, "r") as zin:
        manifest = zin.read("AndroidManifest.xml")
        new_manifest = patch_manifest(manifest, verbose=True, replace_strings=replace_strings)
        boot_name = "assets/bin/Data/boot.config"
        boot = zin.read(boot_name)
        new_boot, dropped = patch_boot_config(boot, keep_xr)
        print("boot.config dropped:", dropped)
        print("new boot.config:\n" + new_boot.decode("utf-8"))

        # Locate XR settings asset (single file or *.splitN parts)
        names = {i.filename for i in zin.infolist()}
        base = "assets/bin/Data/globalgamemanagers.assets"
        part_names = []
        if base in names:
            part_names = [base]
        else:
            n = 0
            while f"{base}.split{n}" in names:
                part_names.append(f"{base}.split{n}")
                n += 1
        if not part_names:
            raise SystemExit("ERROR: globalgamemanagers.assets not found in APK")
        merged = b"".join(zin.read(p) for p in part_names)
        if not keep_xr_settings:
            print(f"patching XR settings in {part_names} ({len(merged)} bytes merged)")
            new_merged = patch_xr_settings(merged)
            if len(new_merged) != len(merged):
                raise SystemExit("ERROR: XR settings patch changed asset size")
            replacement = {}
            pos = 0
            for p, orig in zip(part_names, [zin.read(x) for x in part_names]):
                replacement[p] = new_merged[pos:pos + len(orig)]
                pos += len(orig)
        else:
            print("--keep-xr-settings: XR settings left unchanged")
            replacement = {}

        extra_entries = {}
        if classes2_path:
            extra_entries["classes2.dex"] = open(classes2_path, "rb").read()
        if native_lib_path:
            extra_entries["lib/arm64-v8a/libkordflat.so"] = open(native_lib_path, "rb").read()

        with zipfile.ZipFile(dst, "w") as zout:
            for info in zin.infolist():
                name = info.filename
                if name in extra_entries:
                    continue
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
                elif name in replacement:
                    zout.writestr(new_info, replacement[name])
                    print("replaced", name)
                else:
                    with zin.open(info, "r") as r, zout.open(new_info, "w") as w:
                        while True:
                            buf = r.read(1024 * 1024)
                            if not buf:
                                break
                            w.write(buf)
            for ename, edata in extra_entries.items():
                ei = zipfile.ZipInfo(ename, date_time=(2026, 1, 1, 0, 0, 0))
                ei.compress_type = zipfile.ZIP_DEFLATED
                zout.writestr(ei, edata)
                print(f"added {ename} ({len(edata)} bytes)")
    print("wrote", dst, os.path.getsize(dst), "bytes")


if __name__ == "__main__":
    main()
