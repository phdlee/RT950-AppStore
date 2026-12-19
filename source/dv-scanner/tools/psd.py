"""psd.py real.wav reference.wav - the band levels (re 1 kHz) of two recordings during signal (work30: the RT-950 DMR path)"""
import numpy as np, wave, sys
def psd(fn, t0=None, t1=None):
    w = wave.open(fn); fs = w.getframerate(); x = np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(float); w.close()
    if w.getnchannels() == 2: x = x[::2]
    # the frames with signal: windows whose power is in the top quarter
    N = 2048; segs = [x[i:i + N] for i in range(0, len(x) - N, N)]
    pw = np.array([np.var(s) for s in segs]); thr = np.percentile(pw, 75)
    acc = np.zeros(N // 2 + 1); n = 0
    for s, p in zip(segs, pw):
        if p >= thr: acc += np.abs(np.fft.rfft((s - s.mean()) * np.hanning(N))) ** 2; n += 1
    f = np.fft.rfftfreq(N, 1 / fs); acc /= max(n, 1)
    return f, 10 * np.log10(acc + 1e-9)
fr, pr = psd(sys.argv[1]); fs_, ps = psd(sys.argv[2])
for b in (100, 200, 300, 500, 800, 1000, 1500, 2000, 2400, 2800, 3200, 4000, 5000, 6000):
    i = np.argmin(abs(fr - b)); j = np.argmin(abs(fs_ - b))
    print("%5d Hz  real %6.1f  synth %6.1f  diff %+6.1f" % (b, pr[i] - pr[np.argmin(abs(fr-1000))], ps[j] - ps[np.argmin(abs(fs_-1000))], (pr[i] - pr[np.argmin(abs(fr-1000))]) - (ps[j] - ps[np.argmin(abs(fs_-1000))])))
