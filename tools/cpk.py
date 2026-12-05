"""
cpk.py - read a CEC Dock package (.cpk, "CPK1") without running anything in it: header, entries, settings, categories, the
long description, the icon (as a PNG). Python standard library only (runs on the GitHub Actions runner as it is).

Layout (CECDockerApp/sdk/tools/mkcpk.py): header 256 B | entries (28 B each) | settings (52 B each) | strings | components |
icons | assets. CRC32 (zlib) of the whole file with the CRC field (offset 12) zeroed.
"""
import struct
import zlib

MAGIC = 0x314B5043                     # "CPK1"
CATEGORIES = ["radio", "digital", "aprs", "satellite", "gps", "tools", "utility", "game", "emulator", "skin", "input", "audio",
              "logging", "emergency", "learning", "system"]
PERMS = ["tx", "radio", "chwrite", "gps", "uart", "xram", "bcast", "audio"]
KINDS = {0: "app", 1: "skin", 2: "resident", 3: "keyboard", 4: "popup"}
ROLES = {0: "", 1: "main screen", 2: "radio", 3: "recorder"}
DOCK_SLOTS = [(0x080D0000, 0x1B000, "app"), (0x080F0800, 0xC000, "skin"), (0x080EB000, 0x5000, "resident"),
              (0x080FC800, 0x3000, "input"), (0x080FC800, 0x3000, "popup")]
ICON_RGB = 58 * 58 * 2


class CpkError(Exception):
    pass


def _s(b, o, n):
    return b[o:o + n].split(b"\0")[0].decode("utf-8", errors="replace").strip()


def parse(d):
    """The package as a dict; raises CpkError when it is not a valid package the radio would accept."""
    if len(d) < 256: raise CpkError("too small to be a package")
    magic, hv, api, size, crc = struct.unpack_from("<IHHII", d, 0)
    if magic != MAGIC: raise CpkError("not a CEC Dock package (no CPK1 header) - build it with the SDK (make)")
    if hv != 1: raise CpkError(f"unknown package header version {hv}")
    if size != len(d): raise CpkError(f"the file is {len(d)} B but the header says {size} B (cut off?)")
    if size > 0x20000: raise CpkError("larger than 128 KB: the radio cannot install it")
    t = bytearray(d); t[12:16] = b"\0\0\0\0"
    if zlib.crc32(bytes(t)) & 0xFFFFFFFF != crc: raise CpkError("CRC error: the file is damaged")
    kind, role, cfg, data_kb, perms = struct.unpack_from("<HHHHI", d, 120)
    ncomp, ne, ns, flags = d[132], d[133], d[134], d[135]
    fg, bg, icon_off = struct.unpack_from("<HHI", d, 136)
    asset_off, asset_len, eo, so, sto, sl = struct.unpack_from("<IIIIII", d, 144)
    catbits, about_off = struct.unpack_from("<HH", d, 252)
    if kind > 4: raise CpkError(f"unknown package kind {kind}")
    if data_kb > 64: raise CpkError("data area larger than 64 KB")
    if not 1 <= ncomp <= 7: raise CpkError("no components")
    for i in range(ncomp):
        off, n, k = struct.unpack_from("<IIB", d, 168 + 12 * i)
        if k > 4 or off < 256 or off + n > size or n < 64: raise CpkError(f"component {i} is damaged")
        if struct.unpack_from("<I", d, off)[0] != 0x504D4343: raise CpkError(f"component {i} is not a Dock component")
        exe = struct.unpack_from("<I", d, off + 16)[0]
        lz4 = struct.unpack_from("<H", d, off + 34)[0] & 1
        raw = struct.unpack_from("<I", d, off + 36)[0] if lz4 else n
        base, lim, nm = DOCK_SLOTS[k]
        if exe != base: raise CpkError(f"component {i} is linked for 0x{exe:08X}, a {nm} component must be at 0x{base:08X}")
        if raw > lim: raise CpkError(f"component {i} is too large for the {nm} slot ({raw} B, limit {lim} B)")

    def pool(o, n=200):
        return _s(d, sto + o, n) if 0 <= o and sto + o < size else ""
    date = about = ""
    if about_off and sto + about_off < size:
        a = sto + about_off
        z = d.index(b"\0", a)
        date = d[a:z].decode(errors="replace")
        z2 = d.index(b"\0", z + 1)
        about = d[z + 1:z2].decode("utf-8", errors="replace")
    entries = []
    for i in range(min(ne, 16)):
        o = eo + 28 * i
        if o + 28 > size: break
        name, comp, eid, scr, ef, efg, ebg, eic = struct.unpack_from("<16sBBBBHHI", d, o)
        entries.append({"name": name.split(b"\0")[0].decode(errors="replace"), "screen": scr, "menu": scr == 255 and not (ef & 2),
                        "fg": efg, "bg": ebg, "icon_off": eic, "icon_color": bool(ef & 4)})
    settings = []
    for i in range(min(ns, 32)):
        o = so + 52 * i
        if not so or o + 52 > size: break
        settings.append({"key": _s(d, o, 12), "label": _s(d, o + 12, 20)})
    return {
        "name": _s(d, 16, 16), "version": _s(d, 32, 8), "author": _s(d, 40, 16), "desc": _s(d, 56, 64),
        "about": about, "date": date, "api": api, "size": size, "crc": f"{crc:08X}",
        "kind": KINDS.get(kind, str(kind)), "role": ROLES.get(role, ""), "data_kb": data_kb, "settings_bytes": cfg,
        "perms": [p for i, p in enumerate(PERMS) if perms >> i & 1],
        "categories": [c for i, c in enumerate(CATEGORIES) if catbits >> i & 1],
        "entries": entries, "settings": settings,
        "icon": {"off": icon_off, "color": bool(flags & 2), "fg": fg, "bg": bg},
        "tables_end": min(size, max(eo + 28 * ne, so + 52 * ns if so else 0, sto + sl)),
    }


# ---------------- the icon as a PNG (as the Manager draws it: a rounded tile, 58 x 58 scaled) ----------------
def _c565(v):
    return ((v >> 11 & 31) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31)


def icon_rgba(d, info, scale=2):
    ic = info["icon"]
    size = 58; w = size * scale
    fg = _c565(ic["fg"] or 0xFFFF)
    bg = _c565(ic["bg"] if ic["bg"] else 0x2965)
    raw = None
    if ic["off"]:
        n = ICON_RGB if ic["color"] else 800
        if ic["off"] + n <= len(d): raw = d[ic["off"]:ic["off"] + n]
    R = size * 0.24; g0 = (size - 40) // 2
    px = bytearray(w * w * 4)
    for y in range(w):
        for x in range(w):
            fx, fy = (x + 0.5) / scale, (y + 0.5) / scale
            c, r = min(size - 1, int(fx)), min(size - 1, int(fy))
            # rounded corners (anti-aliased in the scaled image)
            dx = max(0.0, R - min(fx, size - fx)); dy = max(0.0, R - min(fy, size - fy))
            dist = (dx * dx + dy * dy) ** 0.5
            cov = 1.0 if dist <= R - 0.5 else max(0.0, min(1.0, R + 0.5 - dist))
            pr, pg, pb = bg
            if raw is not None and ic["color"]:
                pr, pg, pb = _c565(struct.unpack_from("<H", raw, (r * size + c) * 2)[0])
            elif raw is not None and g0 <= r < g0 + 40 and g0 <= c < g0 + 40:
                gx, gy = c - g0, r - g0
                n = raw[gy * 20 + gx // 2]
                n = n & 15 if gx & 1 else n >> 4
                if n:
                    a = n + (n >> 3)
                    pr = (bg[0] * (16 - a) + fg[0] * a) // 16; pg = (bg[1] * (16 - a) + fg[1] * a) // 16; pb = (bg[2] * (16 - a) + fg[2] * a) // 16
            i = (y * w + x) * 4
            px[i:i + 4] = bytes((pr, pg, pb, int(255 * cov)))
    return w, w, bytes(px)


def png(w, h, rgba):
    def chunk(t, b): return struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b) & 0xFFFFFFFF)
    rows = b"".join(b"\0" + rgba[y * w * 4:(y + 1) * w * 4] for y in range(h))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def icon_png(d, info, scale=2):
    return png(*icon_rgba(d, info, scale))


if __name__ == "__main__":
    import json, sys
    for p in sys.argv[1:]:
        b = open(p, "rb").read()
        i = parse(b)
        print(json.dumps({k: v for k, v in i.items() if k not in ("entries", "settings")}, ensure_ascii=False))
