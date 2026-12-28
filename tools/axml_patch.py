#!/usr/bin/env python3
"""Minimal Android binary XML (AXML) patcher: removes selected empty elements.

No Android SDK / apktool required. Used to strip Quest-only declarations from
AndroidManifest.xml without recompiling resources (apktool 2.9.3 chokes on this
APK's mipmap resources).
"""
import struct

RES_STRING_POOL_TYPE = 0x0001
RES_XML_TYPE = 0x0003
RES_XML_START_ELEMENT_TYPE = 0x0102
RES_XML_END_ELEMENT_TYPE = 0x0103

UTF8_FLAG = 0x100


def parse_string_pool(data: bytes, off: int):
    ctype, hsize, csize = struct.unpack_from("<HHI", data, off)
    assert ctype == RES_STRING_POOL_TYPE, hex(ctype)
    string_count, style_count, flags, strings_start, styles_start = struct.unpack_from("<IIIII", data, off + 8)
    offsets = struct.unpack_from(f"<{string_count}I", data, off + hsize)
    base = off + strings_start
    utf8 = bool(flags & UTF8_FLAG)
    out = []
    for so in offsets:
        p = base + so
        if utf8:
            # utf16 length, then utf8 byte length (each 1 or 2 bytes)
            n = data[p]
            p += 2 if (n & 0x80) else 1
            n = data[p]
            if n & 0x80:
                n = ((n & 0x7F) << 8) | data[p + 1]
                p += 2
            else:
                p += 1
            out.append(data[p:p + n].decode("utf-8", "replace"))
        else:
            n = struct.unpack_from("<H", data, p)[0]
            p += 2
            if n & 0x8000:
                n = ((n & 0x7FFF) << 16) | struct.unpack_from("<H", data, p)[0]
                p += 2
            out.append(data[p:p + n * 2].decode("utf-16-le", "replace"))
    return out


def _start_element_info(chunk: bytes, strings):
    # ResXMLTree_node (16 bytes) + ResXMLTree_attrExt
    ns_idx, name_idx, attr_start, attr_size, attr_count = struct.unpack_from("<IIHHH", chunk, 16)
    name = strings[name_idx] if name_idx < len(strings) else None
    attrs = {}
    base = 16 + attr_start
    for i in range(attr_count):
        a = base + i * attr_size
        ans, aname, raw, _vsize, _res0, dtype, aval = struct.unpack_from("<IIIHBBI", chunk, a)
        an = strings[aname] if aname < len(strings) else ""
        if raw != 0xFFFFFFFF and raw < len(strings):
            value = strings[raw]
        elif dtype == 0x03 and aval < len(strings):
            value = strings[aval]
        else:
            value = aval
        attrs[(strings[ans] if ans != 0xFFFFFFFF and ans < len(strings) else "", an)] = value
    return name, attrs


def patch_manifest(data: bytes, verbose: bool = False) -> bytes:
    """Remove VR-only declarations from a binary AndroidManifest.xml."""
    ctype, hsize, total = struct.unpack_from("<HHI", data, 0)
    if ctype != RES_XML_TYPE:
        raise ValueError(f"not AXML: type={ctype:#x}")
    if total != len(data):
        # still process using actual length
        pass

    # Parse children
    children = []
    pos = hsize
    strings = None
    resmap = None
    while pos + 8 <= len(data):
        t, hs, sz = struct.unpack_from("<HHI", data, pos)
        if sz < 8 or pos + sz > len(data):
            raise ValueError(f"bad chunk at {pos}: type={t:#x} size={sz}")
        chunk = data[pos:pos + sz]
        if t == RES_STRING_POOL_TYPE and strings is None:
            strings = parse_string_pool(data, pos)
        children.append((pos, t, chunk))
        pos += sz
    assert strings is not None

    drop_names = {"uses-feature", "category", "meta-data"}
    drop_values = {
        ("uses-feature", "android:name"): {"android.hardware.vr.headtracking"},
        ("category", "android:name"): {"com.oculus.intent.category.VR"},
        ("meta-data", "android:name"): {
            "com.samsung.android.vr.application.mode",
            "com.oculus.vr.focusaware",
            "com.oculus.supportedDevices",
        },
    }
    key_map = {
        "uses-feature": {(None, "name"), ("http://schemas.android.com/apk/res/android", "name")},
        "category": {(None, "name"), ("http://schemas.android.com/apk/res/android", "name")},
        "meta-data": {(None, "name"), ("http://schemas.android.com/apk/res/android", "name")},
    }

    def should_drop(name, attrs):
        if name not in drop_names:
            return False
        for (ns, an), value in attrs.items():
            for (dname, dattr), vals in drop_values.items():
                if dname == name and dattr.split(":")[-1] == an and value in vals:
                    return True
        return False

    kept = []
    skip_stack = []
    removed = []
    for pos, t, chunk in children:
        if skip_stack:
            kept.append(chunk)  # temporarily, will remove at end
            if t == RES_XML_START_ELEMENT_TYPE:
                name, _attrs = _start_element_info(chunk, strings)
                skip_stack.append(name)
            elif t == RES_XML_END_ELEMENT_TYPE:
                name_idx = struct.unpack_from("<I", chunk, 20)[0]
                name = strings[name_idx] if name_idx < len(strings) else None
                if skip_stack and skip_stack[-1] == name:
                    skip_stack.pop()
            continue
        if t == RES_XML_START_ELEMENT_TYPE:
            name, attrs = _start_element_info(chunk, strings)
            if should_drop(name, attrs):
                skip_stack.append(name)
                removed.append((name, {k[1]: v for k, v in attrs.items()}))
                continue
        kept.append(chunk)

    if skip_stack:
        raise ValueError("unbalanced XML while removing elements")

    # Second pass: rebuild while dropping chunks from removed ranges. Since we
    # already know removal targets, do it cleanly by re-walking with drop state.
    out_chunks = []
    skip_stack = []
    for pos, t, chunk in children:
        if skip_stack:
            if t == RES_XML_START_ELEMENT_TYPE:
                name, _ = _start_element_info(chunk, strings)
                skip_stack.append(name)
            elif t == RES_XML_END_ELEMENT_TYPE:
                name_idx = struct.unpack_from("<I", chunk, 20)[0]
                name = strings[name_idx] if name_idx < len(strings) else None
                if skip_stack and skip_stack[-1] == name:
                    skip_stack.pop()
            continue
        if t == RES_XML_START_ELEMENT_TYPE:
            name, attrs = _start_element_info(chunk, strings)
            if should_drop(name, attrs):
                skip_stack.append(name)
                continue
        out_chunks.append(chunk)

    body = b"".join(out_chunks)
    new_total = hsize + len(body)
    header = struct.pack("<HHI", RES_XML_TYPE, hsize, new_total)
    if verbose:
        print(f"AXML: {len(data)} -> {new_total} bytes, removed {len(removed)} elements")
        for name, attrs in removed:
            print("  removed", name, attrs)
    if not removed:
        raise SystemExit("ERROR: no manifest elements were removed (pattern mismatch)")
    return header + body


if __name__ == "__main__":
    import sys
    if len(sys.argv) != 3:
        print("usage: axml_patch.py <in AndroidManifest.xml> <out AndroidManifest.xml>")
        raise SystemExit(2)
    out = patch_manifest(open(sys.argv[1], "rb").read(), verbose=True)
    open(sys.argv[2], "wb").write(out)
