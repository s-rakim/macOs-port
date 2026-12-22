"""Writes a Windows .res file (manifest, icon, version info) without rc.exe or
windres, for linkers that take .res input (lld does).
Usage: python make_res.py out.res --manifest app.manifest [--icon app.ico]
       [--version 1.2.3.4] [--string Key=Value ...]
"""
import argparse
import struct


def pad4(b):
    return b + b"\0" * ((4 - len(b) % 4) % 4)


def name_or_id(value):
    if isinstance(value, int):
        return struct.pack("<HH", 0xFFFF, value)
    return (value + "\0").encode("utf-16-le")


def resource(rtype, name, data, lang=0x0409, flags=0x1030):
    header = name_or_id(rtype) + name_or_id(name)
    header = pad4(header)
    header += struct.pack("<IHHII", 0, flags, lang, 0, 0)
    head = struct.pack("<II", len(data), 8 + len(header)) + header
    return pad4(head + data)


def icon_resources(path):
    raw = open(path, "rb").read()
    reserved, kind, count = struct.unpack_from("<HHH", raw, 0)
    if reserved != 0 or kind != 1:
        raise SystemExit(f"{path}: not an .ico file")
    out = []
    group = struct.pack("<HHH", 0, 1, count)
    for i in range(count):
        w, h, colors, res, planes, bits, size, offset = struct.unpack_from("<BBBBHHII", raw, 6 + 16 * i)
        out.append(resource(3, i + 1, raw[offset:offset + size], flags=0x1010))
        group += struct.pack("<BBBBHHIH", w, h, colors, res, planes, bits, size, i + 1)
    out.append(resource(14, 1, group, flags=0x1030))
    return out


def version_block(key, value=b"", value_type=1, children=(), value_len=None):
    key_bytes = pad4_offset((key + "\0").encode("utf-16-le"), 6)
    body = key_bytes + value
    body = pad4(body) if children else body
    for child in children:
        body = pad4(body) + child
    length = 6 + len(body)
    if value_len is None:
        value_len = len(value) // 2 if value_type == 1 else len(value)
    return struct.pack("<HHH", length, value_len, value_type) + body


def pad4_offset(b, start):
    total = start + len(b)
    return b + b"\0" * ((4 - total % 4) % 4)


def version_resource(version, strings):
    parts = [int(p) for p in (version.split(".") + ["0"] * 4)[:4]]
    ms = (parts[0] << 16) | parts[1]
    ls = (parts[2] << 16) | parts[3]
    fixed = struct.pack("<13I", 0xFEEF04BD, 0x00010000, ms, ls, ms, ls, 0x3F, 0, 0x40004, 1, 0, 0, 0)
    string_children = []
    for k, v in strings.items():
        val = (v + "\0").encode("utf-16-le")
        string_children.append(version_block(k, val, 1, value_len=len(v) + 1))
    table = version_block("040904B0", b"", 1, string_children, value_len=0)
    sfi = version_block("StringFileInfo", b"", 1, [table], value_len=0)
    var = version_block("Translation", struct.pack("<HH", 0x0409, 0x04B0), 0)
    vfi = version_block("VarFileInfo", b"", 1, [var], value_len=0)
    root = version_block("VS_VERSION_INFO", fixed, 0, [sfi, vfi], value_len=len(fixed))
    return resource(16, 1, root, flags=0x0030)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--manifest")
    ap.add_argument("--icon")
    ap.add_argument("--version", default="1.0.0.0")
    ap.add_argument("--string", action="append", default=[])
    a = ap.parse_args()
    blob = struct.pack("<II", 0, 32) + struct.pack("<HHHH", 0xFFFF, 0, 0xFFFF, 0) + b"\0" * 16
    if a.manifest:
        blob += resource(24, 1, open(a.manifest, "rb").read(), lang=0)
    if a.icon:
        for r in icon_resources(a.icon):
            blob += r
    strings = dict(s.split("=", 1) for s in a.string)
    if strings or a.version:
        strings.setdefault("FileVersion", a.version)
        strings.setdefault("ProductVersion", a.version)
        blob += version_resource(a.version, strings)
    open(a.out, "wb").write(blob)
    print(f"{a.out}: {len(blob)} bytes")


if __name__ == "__main__":
    main()
