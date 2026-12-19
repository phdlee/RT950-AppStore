"""work30 DMR experiment: inv.py in.wav out.wav fc stages leak_hz hf - an inverse of 'stages' 1-pole high passes at fc (with a leak at leak_hz so DC
does not run away) and a high frequency lift hf (y + hf * (y - y1))."""
import math, struct, sys, wave
import numpy as np
src, dst, fc, stages, leak, hf = sys.argv[1], sys.argv[2], float(sys.argv[3]), int(sys.argv[4]), float(sys.argv[5]), float(sys.argv[6])
w = wave.open(src); fs = w.getframerate(); x = np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(float); w.close()
x = x - np.mean(x)
b = math.exp(-2 * math.pi * fc / fs); k = 1 - b; lk = math.exp(-2 * math.pi * leak / fs)
y = x
for _ in range(stages):
    out = np.empty_like(y); acc = 0.0
    for i, v in enumerate(y):
        out[i] = (v + k * acc) / b
        acc = acc * lk + v
    y = out - np.mean(out)
if hf:
    y = y + hf * (y - np.concatenate(([y[0]], y[:-1])))
pk = np.percentile(np.abs(y), 99.5) or 1
y = np.clip(y / pk * 12000, -32000, 32000)
with wave.open(dst, "wb") as o:
    o.setnchannels(1); o.setsampwidth(2); o.setframerate(fs)
    o.writeframes(y.astype(np.int16).tobytes())
