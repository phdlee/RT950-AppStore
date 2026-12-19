"""dvcap.py - reads the Dock's DMR field capture ("[dock] dvcap n ..." log lines: 144 symbols x32 of a sync burst) from the
radio (COM port) or a saved log, and shows each burst: the levels, the sync as read, the slot type both ways, and tries the
BPTC + CRC / RS of the data types for both polarities and for symbol offsets -2..+2.

  python dvcap.py COM55          read the Dock log over CAT (the Manager must be closed)
  python dvcap.py log.txt        a saved log
"""
import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "sdk", "tools"))   # SDK tools (apps/dvscan/tools)

SYNC = {"BSV": 0x755FD7DF75F7, "BSD": 0xDFF57D75DF5D, "MSV": 0x7F7D5DD57DFD, "MSD": 0xD5D7F77FD757,
        "TS1V": 0x5D577F7757FF, "TS1D": 0xF7FDD5DDFD55, "TS2V": 0x7DFFD5F55D5F, "TS2D": 0xD7557F5FF7F5}
DIB = {3: 0b01, 1: 0b00, -1: 0b10, -3: 0b11}


def gmul(a, b):
    p = 0
    while b:
        if b & 1: p ^= a
        a <<= 1
        if a & 0x100: a ^= 0x11D
        b >>= 1
    return p


def rs_ok(m):
    par = [0, 0, 0]
    for x in m[:9]:
        d = x ^ par[2]
        par[2] = par[1] ^ gmul(14, d); par[1] = par[0] ^ gmul(56, d); par[0] = gmul(64, d)
    return [par[2], par[1], par[0]] == m[9:12]


def crc16(b):
    c = 0
    for x in b:
        c ^= x << 8
        for _ in range(8): c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


POS = list(range(4, 12)) + [16 + 15 * r + a for r in range(8) for a in range(11)]


def bptc(bits):
    out = [0] * 12
    for i, a in enumerate(POS):
        b = (a * 181) % 196
        if bits[b if b < 98 else b + 68]: out[i >> 3] |= 0x80 >> (i & 7)
    return out


def sym(v):
    u = v / 32.0
    return 3 if u > 2 else 1 if u > 0 else -1 if u > -2 else -3


def try_burst(s, inv, shift):
    syms = [sym(-v if inv else v) for v in s]
    # burst = symbols 12..143 (CACH 0..11); shift moves the window
    b = syms[12 + shift: 144 + shift] if shift >= 0 else syms[12 + shift: 144 + shift]
    if len(b) < 132: return None
    bits = []
    for x in b: d = DIB[x]; bits += [d >> 1, d & 1]
    mid = 0
    for x in bits[108:156]: mid = mid << 1 | x
    best = min(SYNC, key=lambda k: bin(mid ^ SYNC[k]).count("1"))
    st = bits[98:108] + bits[156:166]
    cc = int("".join(map(str, st[0:4])), 2); dt = int("".join(map(str, st[4:8])), 2)
    m = bptc(bits)
    res = []
    for name, mask in (("LCH", 0x96), ("TLC", 0x99)):
        mm = m[:9] + [x ^ mask for x in m[9:12]]
        if rs_ok(mm): res.append(name + " ok %s" % bytes(mm[:9]).hex())
    for name, mask in (("CSBK", 0xA5A5), ("DHDR", 0xCCCC)):
        c = crc16(m[:10]); got = ((m[10] << 8) | m[11]) ^ mask
        if got in (c, c ^ 0xFFFF): res.append(name + " ok %s" % bytes(m[:10]).hex())
    return best, bin(mid ^ SYNC[best]).count("1"), cc, dt, res


def main():
    src = sys.argv[1]
    if src.upper().startswith("COM"):
        import cpkinstall
        txt = cpkinstall.Radio(port=src).log()
        open("dvcap_log.txt", "w").write(txt)
    else:
        txt = open(src, encoding="utf-8", errors="replace").read()
    caps = {}
    hdr = {}
    for line in txt.splitlines():
        m = re.search(r"dvcap (\d+) ty (\d+) rr (\d+) a (-?\d+) c (-?\d+) sinv (\d+) pol (-?\d+)", line)
        if m: hdr[int(m.group(1))] = m.groups()[1:]; caps[int(m.group(1))] = ""; continue
        m = re.search(r"dvcap (\d+) ([0-9A-F]{72})", line)
        if m and int(m.group(1)) in caps: caps[int(m.group(1))] += m.group(2)
    for n in sorted(caps):
        h = caps[n]
        if len(h) != 288: continue
        s = [b - 256 if b > 127 else b for b in bytes.fromhex(h)]
        ty, rr, a, c, sinv, pol = hdr[n]
        print("== burst %d  ty %s rr %s a %s c %s sinv %s pol %s" % (n, ty, rr, a, c, sinv, pol))
        print("   sync syms:", " ".join("%+d" % sym(v) for v in s[66:90]))
        print("   values   :", " ".join("%d" % v for v in s[60:96]))
        for inv in (0, 1):
            for sh in (-2, -1, 0, 1, 2):
                r = try_burst(s, inv, sh)
                if r and (r[1] <= 4 or r[4]):
                    print("   inv %d shift %+d: sync %s (%d err) cc %d dt %d %s" % (inv, sh, r[0], r[1], r[2], r[3], " ".join(r[4])))


if __name__ == "__main__":
    main()
