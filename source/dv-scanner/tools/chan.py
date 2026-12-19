"""chan.py in.wav out.wav dc lp_hz hp_hz [gain] - a radio audio path model: DC offset (fraction of the peak), 2-pole low pass,
1-pole high pass (AC coupling)."""
import math, struct, sys, wave
src, dst, dc, lp, hp = sys.argv[1], sys.argv[2], float(sys.argv[3]), float(sys.argv[4]), float(sys.argv[5])
g = float(sys.argv[6]) if len(sys.argv) > 6 else 1.0
w = wave.open(src); fs = w.getframerate(); n = w.getnframes(); x = list(struct.unpack("<%dh" % n, w.readframes(n))); w.close()
pk = max(abs(v) for v in x) or 1
y = []
a = math.exp(-2 * math.pi * lp / fs) if lp > 0 else 0.0
s1 = s2 = 0.0
hb = math.exp(-2 * math.pi * hp / fs) if hp > 0 else 1.0
hx = hy = 0.0
for v in x:
    v = float(v)
    if lp > 0:
        s1 = a * s1 + (1 - a) * v; s2 = a * s2 + (1 - a) * s1; v = s2
    if hp > 0:
        o = hb * (hy + v - hx); hx = v; hy = o; v = o
    y.append(v * g + dc * pk)
with wave.open(dst, "wb") as o:
    o.setnchannels(1); o.setsampwidth(2); o.setframerate(fs)
    o.writeframes(b"".join(struct.pack("<h", max(-32767, min(32767, int(v)))) for v in y))
