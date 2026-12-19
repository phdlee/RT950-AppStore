"""gen_dv.py - test signals for the DV Scanner (the Dock's dv module): what the BK4829's FM demodulator gives for DMR, D-STAR,
System Fusion (YSF) and P25 transmissions, as a 48 kHz WAV for the emulator (audio_set_rx).

  DMR    4FSK 4800 sym/s (+-1944 / +-648 Hz), RRC 0.2. An MS sourced (simplex) group call with the voice LC header,
         3 superframes (embedded LC: the call, the talker alias header / block 1), the terminator; an MS data call (data
         header + 3 rate 1/2 blocks: an SMS "HELLO FROM CEC" in UTF-16LE after a 28 byte IP / UDP header); a BS sourced
         (repeater) call on TS2 with the CACH and a CSBK on TS1.
  D-STAR GMSK 4800 bit/s BT 0.5, +-1200 Hz: preamble, frame sync, the header (conv K=3, interleave, scramble), 42 voice frames
         with the sync every 21 and the slow data message "CEC DV SCANNER TEST ".
  YSF    the 40 bit frame sync + random frames; P25 the 48 bit frame sync + NID (NAC 0x293, DUID 5 = LDU1).

  python gen_dv.py out.wav
"""
import math
import random
import struct
import sys
import wave

FS = 48000
SPS = FS // 4800                      # 10
random.seed(5)


# ---------------------------------------------------------------- helpers
def bits_of(data, n=None):
    out = []
    for b in data:
        out += [(b >> (7 - i)) & 1 for i in range(8)]
    return out if n is None else out[:n]


def bits_val(v, n):
    return [(v >> (n - 1 - i)) & 1 for i in range(n)]


def rrc(alpha, sps, span):
    n = span * sps
    h = []
    for i in range(-n, n + 1):
        t = i / sps
        if abs(t) < 1e-9:
            v = 1 - alpha + 4 * alpha / math.pi
        elif abs(abs(4 * alpha * t) - 1) < 1e-9:
            v = alpha / math.sqrt(2) * ((1 + 2 / math.pi) * math.sin(math.pi / (4 * alpha)) + (1 - 2 / math.pi) * math.cos(math.pi / (4 * alpha)))
        else:
            v = (math.sin(math.pi * t * (1 - alpha)) + 4 * alpha * t * math.cos(math.pi * t * (1 + alpha))) / (math.pi * t * (1 - (4 * alpha * t) ** 2))
        h.append(v)
    s = sum(h)
    return [v / s * sps for v in h]


RRC = rrc(0.2, SPS, 4)


def shape_4fsk(syms):
    """symbols (+-1, +-3) -> discriminator baseband (Hz)"""
    n = len(syms) * SPS + len(RRC)
    y = [0.0] * n
    for k, s in enumerate(syms):
        for j, h in enumerate(RRC):
            y[k * SPS + j] += s * 648.0 * h
    return y[len(RRC) // 2: len(RRC) // 2 + len(syms) * SPS]


def shape_gmsk(bits, bt=0.5, dev=1200.0):
    span = 3
    g = []
    for i in range(-span * SPS, span * SPS + 1):
        t = i / SPS
        g.append(math.exp(-2 * math.pi ** 2 * bt ** 2 * t * t / math.log(2)))
    s = sum(g)
    g = [v / s for v in g]
    nrz = []
    for b in bits:
        nrz += [1.0 if b else -1.0] * SPS
    y = [0.0] * (len(nrz) + len(g))
    for i, v in enumerate(nrz):
        if v:
            for j, h in enumerate(g):
                y[i + j] += v * h
    return [v * dev for v in y[len(g) // 2: len(g) // 2 + len(nrz)]]


def noise(sec, amp=900.0):
    return [random.gauss(0, amp) for _ in range(int(sec * FS))]


DIBIT_SYM = {(0, 1): 3, (0, 0): 1, (1, 0): -1, (1, 1): -3}


def dibits_to_syms(bits):
    return [DIBIT_SYM[(bits[i], bits[i + 1])] for i in range(0, len(bits), 2)]


# ---------------------------------------------------------------- DMR
SYNC_BS_VOICE = 0x755FD7DF75F7
SYNC_BS_DATA = 0xDFF57D75DF5D
SYNC_MS_VOICE = 0x7F7D5DD57DFD
SYNC_MS_DATA = 0xD5D7F77FD757


def gmul(a, b):
    p = 0
    while b:
        if b & 1:
            p ^= a
        a <<= 1
        if a & 0x100:
            a ^= 0x11D
        b >>= 1
    return p


RS_POLY = [64, 56, 14, 1]


def rs129(msg):
    par = [0, 0, 0]
    for m in msg:
        d = m ^ par[2]
        par[2] = par[1] ^ gmul(RS_POLY[2], d)
        par[1] = par[0] ^ gmul(RS_POLY[1], d)
        par[0] = gmul(RS_POLY[0], d)
    return [par[2], par[1], par[0]]


def crc_ccitt(data):
    c = 0
    for b in data:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) if c & 0x8000 else (c << 1)
            c &= 0xFFFF
    return c ^ 0xFFFF


BPTC_POS = list(range(4, 12)) + [p for s in (16, 31, 46, 61, 76, 91, 106, 121) for p in range(s, s + 11)]
assert len(BPTC_POS) == 96


def bptc196(data12):
    d = bits_of(data12)
    deint = [0] * 196
    for i, p in enumerate(BPTC_POS):
        deint[p] = d[i]
    raw = [0] * 196
    for a in range(196):
        raw[(a * 181) % 196] = deint[a]
    return raw


def full_lc(flco, dst, src, opts=0):
    return [flco & 0x3F, 0, opts, (dst >> 16) & 255, (dst >> 8) & 255, dst & 255, (src >> 16) & 255, (src >> 8) & 255, src & 255]


def data_burst(cc, dt, payload12, sync):
    raw = bptc196(payload12)
    st = bits_val(cc, 4) + bits_val(dt, 4) + [0] * 12
    return raw[:98] + st[:10] + bits_val(sync, 48) + st[10:] + raw[98:]


def lc_burst(cc, dt, lc9, sync):
    mask = [0x96] * 3 if dt == 1 else [0x99] * 3
    p = rs129(lc9)
    return data_burst(cc, dt, lc9 + [p[i] ^ mask[i] for i in range(3)], sync)


def csbk_burst(cc, csbk10, sync):
    c = crc_ccitt(csbk10) ^ 0xA5A5
    return data_burst(cc, 3, csbk10 + [c >> 8, c & 255], sync)


def emb_lc(lc9):
    """72 bit LC -> 4 fragments of 32 bits (BPTC 128,72 without the Hamming parity, CRC5 = sum mod 31)"""
    d = bits_of(lc9)
    crc = sum(lc9) % 31
    m = [0] * 128
    i = 0
    for r in range(7):
        n = 11 if r < 2 else 10
        for c in range(n):
            m[r * 16 + c] = d[i]
            i += 1
    for k, pos in enumerate((42, 58, 74, 90, 106)):
        m[pos] = (crc >> (4 - k)) & 1
    raw = [0] * 128
    b = 0
    for a in range(128):
        raw[a] = m[b]
        b += 16
        if b > 127:
            b -= 127
    return [raw[i * 32:(i + 1) * 32] for i in range(4)]


def voice_burst(cc, sync=None, lcss=0, frag=None):
    v = [random.getrandbits(1) for _ in range(216)]
    if sync is not None:
        mid = bits_val(sync, 48)
    else:
        emb = bits_val(cc, 4) + [0] + bits_val(lcss, 2) + [0] * 9
        mid = emb[:8] + (frag or [0] * 32) + emb[8:]
    return v[:108] + mid + v[108:]


def ta_lcs(alias):
    """talker alias header + block 1 (8 bit ISO): 49 + 56 bits of the text"""
    b = []
    for ch in alias.encode('latin-1'):
        b += bits_val(ch, 8)
    b += [0] * (49 + 56 * 3 - len(b))
    hdr = [0x04, 0x00, (1 << 6) | (len(alias) << 1) | b[0]] + [int(''.join(map(str, b[1 + 8 * i:9 + 8 * i])), 2) for i in range(6)]
    blk = [0x05, 0x00] + [int(''.join(map(str, b[49 + 8 * i:57 + 8 * i])), 2) for i in range(7)]
    return hdr, blk


def cach(slot, lcss=0):
    tact = [1, slot, (lcss >> 1) & 1, lcss & 1, 0, 0, 0]
    c = [random.getrandbits(1) for _ in range(24)]
    for i, p in enumerate((0, 4, 8, 12, 14, 18, 22)):
        c[p] = tact[i]
    return c


def ms_frames(bursts):
    """MS sourced: a burst every 60 ms (288 symbols): the burst, then 156 symbols of no carrier"""
    out = []
    for b in bursts:
        out += shape_4fsk(dibits_to_syms(b))
        out += noise(156 / 4800.0)
    return out


def dmr_ms_call(cc=1, dst=91, src=4500123, alias="DS1CEC"):
    lc = full_lc(0, dst, src)
    frags = emb_lc(lc)
    hdr, blk = ta_lcs(alias)
    fr_h, fr_b = emb_lc(hdr), emb_lc(blk)
    bursts = [lc_burst(cc, 1, lc, SYNC_MS_DATA), lc_burst(cc, 1, lc, SYNC_MS_DATA)]
    for sf in range(3):
        f = (frags, fr_h, fr_b)[sf]
        bursts.append(voice_burst(cc, SYNC_MS_VOICE))
        for i, lcss in enumerate((1, 3, 3, 2)):
            bursts.append(voice_burst(cc, None, lcss, f[i]))
        bursts.append(voice_burst(cc, None, 0, None))
    bursts.append(lc_burst(cc, 2, lc, SYNC_MS_DATA))
    return ms_frames(bursts)


def dmr_ms_sms(cc=1, dst=4500200, src=4500123, text="HELLO FROM CEC"):
    payload = [0x45, 0, 0, 0] + [0] * 24 + list(text.encode('utf-16-le'))
    nblk = (len(payload) + 4 + 11) // 12
    payload += [0] * (nblk * 12 - 4 - len(payload)) + [0x12, 0x34, 0x56, 0x78]
    hdr = [0x82, 0x40, (dst >> 16) & 255, (dst >> 8) & 255, dst & 255, (src >> 16) & 255, (src >> 8) & 255, src & 255, nblk, 0]
    c = crc_ccitt(hdr) ^ 0xCCCC
    bursts = [data_burst(cc, 6, hdr + [c >> 8, c & 255], SYNC_MS_DATA)]
    for i in range(nblk):
        bursts.append(data_burst(cc, 7, payload[i * 12:(i + 1) * 12], SYNC_MS_DATA))
    return ms_frames(bursts)


def dmr_bs_call(cc=3, dst=450, src=4501777):
    """repeater downlink: a burst every 30 ms (CACH + burst), TS2 the call, TS1 a CSBK then idle"""
    lc = full_lc(0, dst, src)
    frags = emb_lc(lc)
    ts2 = [lc_burst(cc, 1, lc, SYNC_BS_DATA)]
    for sf in range(2):
        ts2.append(voice_burst(cc, SYNC_BS_VOICE))
        for i, lcss in enumerate((1, 3, 3, 2)):
            ts2.append(voice_burst(cc, None, lcss, frags[i]))
        ts2.append(voice_burst(cc, None, 0, None))
    ts2.append(lc_burst(cc, 2, lc, SYNC_BS_DATA))
    csbk = [0x3D, 0x00, 0, 0, (dst >> 16) & 255, (dst >> 8) & 255, dst & 255, (src >> 16) & 255, (src >> 8) & 255, src & 255]
    idle = [0] * 12
    out = []
    for i, b in enumerate(ts2):
        b1 = csbk_burst(cc, csbk, SYNC_BS_DATA) if i < 2 else data_burst(cc, 9, idle, SYNC_BS_DATA)
        out += dibits_to_syms(cach(0) + b1) + dibits_to_syms(cach(1) + b)
    return shape_4fsk(out)


# ---------------------------------------------------------------- D-STAR
def dstar_pn(n):
    reg, o = 0x7F, []
    for _ in range(n):
        b = ((reg >> 6) ^ (reg >> 3)) & 1
        o.append(b)
        reg = ((reg << 1) | b) & 0x7F
    return o


def crc_x25(data):
    c = 0xFFFF
    for b in data:
        c ^= b
        for _ in range(8):
            c = (c >> 1) ^ 0x8408 if c & 1 else c >> 1
    return c ^ 0xFFFF


def lsb_bits(data):
    out = []
    for b in data:
        out += [(b >> i) & 1 for i in range(8)]
    return out


def dstar_k(i):
    k = 0
    seq = []
    for _ in range(660):
        seq.append(k)
        k += 24
        if k >= 672:
            k -= 671
        elif k >= 660:
            k -= 647
    return seq


KSEQ = dstar_k(0)
assert sorted(KSEQ) == list(range(660))


def dstar_header(my="DS1CEC", my2="ID51", your="CQCQCQ", r1="DIRECT", r2="DIRECT"):
    f = lambda s, n: list(s.ljust(n)[:n].encode('ascii'))
    h = [0, 0, 0] + f(r2, 8) + f(r1, 8) + f(your, 8) + f(my, 8) + f(my2, 4)
    c = crc_x25(h)
    h += [c & 255, c >> 8]
    u = lsb_bits(h) + [0, 0]
    s1 = s2 = 0
    coded = []
    for b in u:
        coded += [b ^ s1 ^ s2, b ^ s2]
        s2, s1 = s1, b
    assert len(coded) == 660
    air = [coded[KSEQ[i]] for i in range(660)]           # work30: sent bit i = coded bit k(i) (checked on a real ICOM header)
    pn = dstar_pn(660)
    return [air[i] ^ pn[i] for i in range(660)]


def dstar_tx(text="CEC DV SCANNER TEST "):
    bits = [1, 0] * 32 + [1, 1, 1, 0, 1, 1, 0, 0, 1, 0, 1, 0, 0, 0, 0] + dstar_header()
    blocks = []
    t = text.ljust(20)[:20]
    for n in range(4):
        blocks.append([0x40 | n] + list(t[n * 5:n * 5 + 5].encode('ascii')))
    while len(blocks) < 10:
        blocks.append([0x66] * 6)
    x = [0x70, 0x4F, 0x93]
    for fr in range(42):
        voice = [random.getrandbits(1) for _ in range(72)]
        k = fr % 21
        if k == 0:
            data = [0x55, 0x2D, 0x16]
        else:
            blk = blocks[(k - 1) // 2]
            half = blk[0:3] if (k - 1) % 2 == 0 else blk[3:6]
            data = [half[i] ^ x[i] for i in range(3)]
        bits += voice + lsb_bits(data)
    bits += [1, 0] * 16 + [0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1]
    return shape_gmsk(bits)


# ---------------------------------------------------------------- YSF / P25 (sync only)
def ysf_tx(frames=5):
    out = []
    for _ in range(frames):
        out += bits_val(0xD471C9634D, 40) + [random.getrandbits(1) for _ in range(920)]
    return shape_4fsk(dibits_to_syms(out))


def p25_tx(frames=3, nac=0x293):
    out = []
    for _ in range(frames):
        out += bits_val(0x5575F5FF77FF, 48) + bits_val(nac, 12) + bits_val(5, 4) + [random.getrandbits(1) for _ in range(1728 - 64)]
    return shape_4fsk(dibits_to_syms(out))


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "dv_test.wav"
    inv = "-inv" in sys.argv
    sig = noise(0.6)
    for part in (dmr_ms_call(), noise(0.5), dmr_ms_sms(), noise(0.5), dmr_bs_call(), noise(0.5), dstar_tx(), noise(0.5),
                 ysf_tx(), noise(0.5), p25_tx(), noise(0.8)):
        sig += part
    k = (-1.0 if inv else 1.0) / 3000.0 * 0.7
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(FS)
        w.writeframes(b"".join(struct.pack("<h", max(-32767, min(32767, int((v + random.gauss(0, 60)) * k * 32767)))) for v in sig))
    print("%s: %.1f s" % (path, len(sig) / FS))


if __name__ == "__main__":
    main()
