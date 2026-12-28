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


def rebuild_string_pool(chunk: bytes, replace_strings: dict) -> tuple:
    """Replace exact string entries in a RES_STRING_POOL chunk (UTF-16LE or UTF-8, no styles)."""
    ctype, hsize, csize = struct.unpack_from("<HHI", chunk, 0)
    assert ctype == RES_STRING_POOL_TYPE, hex(ctype)
    string_count, style_count, flags, strings_start, styles_start = struct.unpack_from("<IIIII", chunk, 8)
    if style_count != 0:
        raise ValueError(f"rebuild_string_pool: style_count={style_count} unsupported")

    strings = parse_string_pool(chunk, 0)
    replaced = []
    new_strings = []
    for s in strings:
        if s in replace_strings:
            ns = replace_strings[s]
            replaced.append((s, ns))
            new_strings.append(ns)
        else:
            new_strings.append(s)

    if not replaced:
        return chunk, strings, []

    utf8 = bool(flags & UTF8_FLAG)
    offsets = []
    blob = bytearray()
    for s in new_strings:
        offsets.append(len(blob))
        if utf8:
            u16_len = len(s.encode("utf-16-le")) // 2
            u8_bytes = s.encode("utf-8")
            u8_len = len(u8_bytes)
            for n in (u16_len, u8_len):
                if n >= 0x80:
                    blob.append(((n >> 8) & 0x7F) | 0x80)
                    blob.append(n & 0xFF)
                else:
                    blob.append(n)
            blob.extend(u8_bytes)
            blob.append(0)
        else:
            u16 = s.encode("utf-16-le")
            u16_len = len(u16) // 2
            if u16_len >= 0x8000:
                blob.extend(struct.pack("<HH", ((u16_len >> 16) & 0x7FFF) | 0x8000, u16_len & 0xFFFF))
            else:
                blob.extend(struct.pack("<H", u16_len))
            blob.extend(u16)
            blob.extend(b"\x00\x00")

    # Pad string data to 4-byte boundary
    while len(blob) % 4 != 0:
        blob.append(0)

    new_strings_start = hsize + 4 * len(offsets)
    new_csize = new_strings_start + len(blob)
    header = struct.pack(
        "<HHIIIIII",
        RES_STRING_POOL_TYPE,
        hsize,
        new_csize,
        len(new_strings),
        0,
        flags,
        new_strings_start,
        0,
    )
    off_table = struct.pack(f"<{len(offsets)}I", *offsets)
    new_chunk = header + off_table + bytes(blob)
    assert len(new_chunk) == new_csize
    return new_chunk, new_strings, replaced


def patch_manifest(data: bytes, verbose: bool = False, replace_strings: dict = None) -> bytes:
    """Remove VR-only declarations (and optionally replace strings) in binary AndroidManifest.xml."""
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
    replaced = []
    while pos + 8 <= len(data):
        t, hs, sz = struct.unpack_from("<HHI", data, pos)
        if sz < 8 or pos + sz > len(data):
            raise ValueError(f"bad chunk at {pos}: type={t:#x} size={sz}")
        chunk = data[pos:pos + sz]
        if t == RES_STRING_POOL_TYPE and strings is None:
            if replace_strings:
                chunk, strings, replaced = rebuild_string_pool(chunk, replace_strings)
            else:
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
        print(f"AXML: {len(data)} -> {new_total} bytes, removed {len(removed)} elements, replaced {len(replaced)} strings")
        for name, attrs in removed:
            print("  removed", name, attrs)
        for old_s, new_s in replaced:
            print(f"  replaced string: {old_s!r} -> {new_s!r}")
    if not removed:
        raise SystemExit("ERROR: no manifest elements were removed (pattern mismatch)")
    if replace_strings and not replaced:
        raise SystemExit("ERROR: requested string replacements did not match any manifest string")
    return header + body


if __name__ == "__main__":
    import sys
    if len(sys.argv) != 3:
        print("usage: axml_patch.py <in AndroidManifest.xml> <out AndroidManifest.xml>")
        raise SystemExit(2)
    out = patch_manifest(open(sys.argv[1], "rb").read(), verbose=True)
    open(sys.argv[2], "wb").write(out)
