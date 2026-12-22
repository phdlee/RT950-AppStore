"""emutest.py — CEC Remote on the emulator (CECRMT1 PC side, docs/REMOTE.md).

    python -I emutest.py pool     install remote.cpk, hello, link, transceiver + HF receiver shots -> apps/remote/build/shots/
"""
import json
import math
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
KIT = os.path.normpath(os.path.join(HERE, "..", "..", "CECDockerApp"))
REMOTE = os.path.join(KIT, "apps", "remote")
SHOTS = os.path.join(REMOTE, "build", "shots")
CPK = os.path.join(REMOTE, "build", "remote.cpk")
sys.path.insert(0, os.path.join(KIT, "sdk", "tools"))
os.environ.setdefault(
    "DOCK_FIRMWARE",
    os.path.normpath(os.path.join(KIT, "..", "CECRT950ProBase", "build", "CECRT950ProBase.BTF")),
)
import docktest
import cpkinstall

fails = 0


def check(ok, what, detail=""):
    global fails
    print("  [%s] %s %s" % ("PASS" if ok else "FAIL", what, detail))
    fails += 0 if ok else 1


STEP = [
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623,
    27086, 29794, 32767,
]
IDX = [-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8]


class Ima:
    def __init__(s):
        s.pred, s.idx = 0, 0

    def enc(s, x):
        st = STEP[s.idx]
        diff = x - s.pred
        c = 0
        if diff < 0:
            c = 8
            diff = -diff
        if diff >= st:
            c |= 4
            diff -= st
        if diff >= st >> 1:
            c |= 2
            diff -= st >> 1
        if diff >= st >> 2:
            c |= 1
        s.dec(c)
        return c

    def dec(s, c):
        st = STEP[s.idx]
        d = st >> 3
        if c & 4:
            d += st
        if c & 2:
            d += st >> 1
        if c & 1:
            d += st >> 2
        s.pred = max(-32768, min(32767, s.pred - d if c & 8 else s.pred + d))
        s.idx = max(0, min(88, s.idx + IDX[c & 15]))
        return s.pred


def frames(rate, secs, hz, n=240):
    e = Ima()
    out = []
    t = 0
    for _ in range(int(rate * secs / n)):
        b = bytearray(struct.pack("<hB", e.pred, e.idx))
        for i in range(0, n, 2):
            a = int(12000 * math.sin(2 * math.pi * hz * (t + i) / rate))
            c = int(12000 * math.sin(2 * math.pi * hz * (t + i + 1) / rate))
            b.append(e.enc(a) | e.enc(c) << 4)
        t += n
        out.append(bytes(b))
    return out


def reply(link, e, lead, n, secs=0.5):
    got = b""
    for _ in range(int(secs / 0.05)):
        e.tool("emulator_run", seconds=0.05)
        got += link.read(512)
        i = got.find(lead)
        if i >= 0 and len(got) >= i + n:
            return got[i : i + n]
    return got[:n]


def pkt(seq, p):
    return b"\xA5A" + struct.pack("<HHI", seq, len(p), zlib.crc32(p)) + p


def ctrl(link, e, op, vfo=0, v=0):
    link.write(b"\xA5K" + struct.pack("<BBI", op, vfo, v))
    e.tool("emulator_run", seconds=0.35)


def shot(e, name):
    os.makedirs(SHOTS, exist_ok=True)
    p = os.path.join(SHOTS, name)
    e.tool("screenshot", path=p)
    return p


def pool():
    cli, fw = docktest.config()
    e = docktest.Emu(cli, fw)
    link = docktest.EmuLink(e)
    r = cpkinstall.Radio(link=link)
    try:
        print("  " + docktest.put_std_fonts(e, r), flush=True)
        r.install(open(CPK, "rb").read())
        e.tool("emulator_run", seconds=8)
        r.run("CEC Remote")
        e.tool("emulator_run", seconds=2)
        shot(e, "shot1.png")

        link.reset_input_buffer()
        link.write(b"CECRMT1\n")
        e.tool("emulator_run", seconds=0.4)
        a = link.read(32)
        check(len(a) >= 16 and a[:5] == b"RMTOK", "hello RMTOK", a[:16].hex())
        if len(a) >= 16:
            caps = a[12]
            check(a[5] >= 2, "protocol ver >= 2", "ver=%d" % a[5])
            check(caps & 1, "caps: receiver audio", "caps=0x%02x" % caps)

        link.write(b"\xA5B" + struct.pack("<I", 921600))
        a = reply(link, e, b"\x5Ab", 6)
        check(a[:2] == b"\x5Ab", "speed switch", a.hex())
        e.tool("emulator_run", seconds=0.15)
        link.write(b"CECRMT1\n")
        a = reply(link, e, b"RMTOK", 16)
        check(a[:5] == b"RMTOK", "hello at 921600")

        link.write(b"\xA5F" + struct.pack("<HB", 16000, 1))
        a = reply(link, e, b"\x5Af", 5)
        check(a[:2] == b"\x5Af", "format IMA ADPCM", a.hex())
        e.tool("emulator_run", seconds=0.5)
        shot(e, "shot2.png")

        ctrl(link, e, 0)
        link.write(b"\xA5U\x01")
        fr = frames(16000, 2.0, 880)
        seq = 0
        for i, p in enumerate(fr):
            seq += 1
            link.write(pkt(seq, p))
            e.tool("emulator_run", seconds=0.02)
            if i % 25 == 0:
                ctrl(link, e, 0)
        e.tool("emulator_run", seconds=0.8)
        shot(e, "shot3.png")

        st = [i for i in range(len(link.read(4096)) - 11) if False]
        got = b""
        e.tool("emulator_run", seconds=0.3)
        got += link.read(4096)
        vst = [i for i in range(len(got) - 3) if got[i] == 0x5A and got[i + 1] == ord("V")]
        check(len(vst) >= 1, "state frames V", len(vst))

        ctrl(link, e, 16, 0, 1)
        ctrl(link, e, 17, 0, 7074000)
        e.tool("emulator_run", seconds=1.2)
        log = e.tool("app_log", all=True)
        check("HF radio" in log or "Si4732" in log, "HF receiver mode in log", "")
        shot(e, "shot4.png")

        ctrl(link, e, 14, 0, 1)
        e.tool("emulator_run", seconds=0.6)
        shot(e, "shot5.png")

        link.write(b"\xA5T\x01")
        e.tool("emulator_run", seconds=0.25)
        a = link.read(128)
        check(b"\x5At\x01" in a or b"\x5At\x02" in a, "PTT reply", a.hex())
        link.write(b"\xA5T\x00")
        e.tool("emulator_run", seconds=0.4)

        link.write(b"\xA5X")
        e.tool("emulator_run", seconds=1.5)
        log = e.tool("app_log", all=True)
        check("remote: hello" in log, "log: entered live", "")
        check("remote: quit by the PC" in log or "remote: exit" in log, "log: quit or exit", "")
    finally:
        e.close()
    print("== %s (%d shots in %s)" % ("ALL PASSED" if not fails else "%d FAILED" % fails, 5, SHOTS))
    return fails


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "pool"
    if cmd != "pool":
        sys.exit("usage: emutest.py pool")
    sys.exit(pool())