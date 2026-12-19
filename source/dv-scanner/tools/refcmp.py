"""refcmp.py rt.wav ref.wav [out_prefix] - work30: the RT-950's receive audio path measured against a reference recording of the
same transmission (an SDR + DSD+ raw audio WAV, any rate): lines the two up (offset, clock rate), gives the response per band
(gain dB re 1 kHz, coherence = how linear it is) and fits a least squares correction filter (FIR at 24 kHz, rt -> ref) with its
error. Writes out_prefix_fir.json (the taps) and out_prefix_fixed_48k.wav (rt through the filter, for dvhost / DSD+).

    python refcmp.py dmr5_48k.wav sdr_dmr5.wav dmr5
"""
import json, sys, wave
import numpy as np

FS = 24000


def load(fn):
    w = wave.open(fn); fs = w.getframerate(); ch = w.getnchannels(); sw = w.getsampwidth()
    raw = w.readframes(w.getnframes()); w.close()
    x = np.frombuffer(raw, {1: np.uint8, 2: np.int16, 4: np.int32}[sw]).astype(float)
    if sw == 1: x -= 128
    if ch > 1: x = x.reshape(-1, ch)[:, 0]
    if fs != FS:                                                  # to 24 kHz (linear interpolation after a crude low pass)
        if fs > FS:
            k = int(round(fs / FS)); x = np.convolve(x, np.ones(k) / k, "same")
        t = np.arange(0, len(x) / fs, 1 / FS); x = np.interp(t, np.arange(len(x)) / fs, x)
    return x - np.mean(x)


def envelope(x, n=240):                                         # 10 ms power: where the signal is
    m = len(x) // n
    return np.sqrt(np.mean(x[:m * n].reshape(m, n) ** 2, axis=1))


def xcorr_lag(a, b, maxlag):
    best, bl = -1e30, 0
    for lag in range(-maxlag, maxlag + 1):
        if lag >= 0: u, v = a[lag:], b[:len(b) - lag] if lag else b
        else: u, v = a[:lag], b[-lag:]
        n = min(len(u), len(v))
        if n < 100: continue
        c = np.dot(u[:n], v[:n]) / np.sqrt(np.dot(u[:n], u[:n]) * np.dot(v[:n], v[:n]) + 1e-9)
        if abs(c) > best: best, bl = abs(c), lag
    return bl, best


def main():
    rt, ref = load(sys.argv[1]), load(sys.argv[2])
    out = sys.argv[3] if len(sys.argv) > 3 else "refcmp"
    # 1) coarse: envelopes (10 ms)
    ea, eb = envelope(rt), envelope(ref)
    ea = (ea > np.median(ea) * 2).astype(float); eb = (eb > np.median(eb) * 2).astype(float)
    lag_e, ce = xcorr_lag(ea - ea.mean(), eb - eb.mean(), min(len(ea), len(eb)) // 2)
    off = lag_e * 240                                             # rt sample = ref sample + off
    print("coarse offset %.3f s (envelope match %.2f)" % (off / FS, ce))
    # 2) fine offset and clock rate: sample correlation in blocks along the recording
    pts = []
    for s0 in range(max(0, off), len(rt) - 48000, 24000 * 5):
        a = rt[s0:s0 + 24000]; r0 = s0 - off
        if r0 - 200 < 0 or r0 + 24200 > len(ref) or np.std(a) < 1: continue
        lag, c = xcorr_lag(a, ref[r0 - 200:r0 + 24200], 200)
        if c > 0.3: pts.append((s0, s0 - (r0 - 200) - 200 + 200 - lag, c))
    if len(pts) < 2: print("could not line the recordings up (no common signal?)"); return
    s = np.array([p[0] for p in pts], float); o = np.array([off + (pts[i][0] - s[i]) for i in range(len(pts))], float)
    lags = np.array([xcorr_lag(rt[int(p[0]):int(p[0]) + 24000], ref[int(p[0]) - off - 200:int(p[0]) - off + 24200], 200)[0] for p in pts])
    oo = off - 200 + lags * 0                                     # placeholder kept simple: the lag is relative to ref - 200
    rel = np.array([int(p[0]) - (int(p[0]) - off - 200 + 200 - l) for p, l in zip(pts, lags)], float)   # rt index - ref index
    A = np.vstack([s, np.ones_like(s)]).T; drift, base = np.linalg.lstsq(A, rel, rcond=None)[0]
    print("fine offset %.1f samples, clock difference %.1f ppm, %d blocks (best corr %.2f)" % (base, drift * 1e6, len(pts), max(p[2] for p in pts)))
    # ref resampled onto rt's timeline
    tr = np.arange(len(rt), dtype=float); src = tr - (base + drift * tr)
    ok = (src >= 0) & (src < len(ref) - 1)
    refa = np.zeros_like(rt); refa[ok] = np.interp(src[ok], np.arange(len(ref)), ref)
    # where both have signal
    act = np.repeat((envelope(rt) > np.median(envelope(rt)) * 2) & (envelope(refa) > np.median(envelope(refa)) * 2 + 1e-9), 240)
    act = np.concatenate([act, np.zeros(len(rt) - len(act), bool)])[:len(rt)] & ok
    print("common signal %.1f s" % (act.sum() / FS))
    # 3) response: Welch cross spectra over the common parts
    N = 2048; win = np.hanning(N); Sxx = Syy = Sxy = 0
    for i in range(0, len(rt) - N, N // 2):
        if act[i:i + N].mean() < 0.9: continue
        X = np.fft.rfft(refa[i:i + N] * win); Y = np.fft.rfft(rt[i:i + N] * win)
        Sxx = Sxx + abs(X) ** 2; Syy = Syy + abs(Y) ** 2; Sxy = Sxy + np.conj(X) * Y
    f = np.fft.rfftfreq(N, 1 / FS); H = Sxy / (Sxx + 1e-9); coh = abs(Sxy) ** 2 / (Sxx * Syy + 1e-9)
    i1k = np.argmin(abs(f - 1000))
    print("\n band     gain(dB re 1k)  phase(deg)  coherence (1 = a linear filter)")
    for b in (100, 150, 200, 300, 400, 500, 700, 1000, 1500, 2000, 2400, 2800, 3200, 4000):
        i = np.argmin(abs(f - b))
        print("%5d Hz  %+7.1f        %+7.0f      %.2f" % (b, 20 * np.log10(abs(H[i]) / abs(H[i1k]) + 1e-12), np.degrees(np.angle(H[i] / H[i1k])), coh[i]))
    # 4) the correction: FIR (L taps) with rt -> ref, least squares on the common parts
    L = 63; idx = np.where(act[L:len(rt) - L])[0] + L; idx = idx[::3]
    X = np.stack([rt[idx + k - L // 2] for k in range(L)], 1); y = refa[idx]
    g, *_ = np.linalg.lstsq(X, y, rcond=None)
    e0 = np.var(y - X[:, L // 2] * (np.dot(X[:, L // 2], y) / np.dot(X[:, L // 2], X[:, L // 2])))
    e1 = np.var(y - X @ g)
    print("\nFIR %d taps: residual %.1f %% of the reference power (a gain alone: %.1f %%)" % (L, 100 * e1 / np.var(y), 100 * e0 / np.var(y)))
    json.dump({"fs": FS, "taps": [float(v) for v in g]}, open(out + "_fir.json", "w"))
    z = np.convolve(rt, g[::-1], "same"); z = z / (np.percentile(abs(z), 99.5) + 1e-9) * 12000
    z48 = np.interp(np.arange(0, len(z), 0.5), np.arange(len(z)), z)
    with wave.open(out + "_fixed_48k.wav", "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(48000); w.writeframes(np.clip(z48, -32000, 32000).astype(np.int16).tobytes())
    print("wrote %s_fir.json, %s_fixed_48k.wav" % (out, out))


if __name__ == "__main__":
    main()
