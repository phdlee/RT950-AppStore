"""D-STAR test signals for the analysis log: bit errors, late entry, GPS / D-PRS and the header in the slow data.
python gen_ds.py out.wav ber late [sil]   (ber 0.01 = 1 % bit errors, late 1 = joined mid-call, sil = AMBE silence) - work30
then chan.py in.wav out.wav dc lp_hz hp_hz: a receiver audio path (the RT-950 failure was reproduced with hp 300)"""
import random, struct, sys, wave
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_dv as g

out, ber, late = sys.argv[1], float(sys.argv[2]), sys.argv[3] == "1"
sil = len(sys.argv) > 4 and sys.argv[4] == "sil"          # AMBE silence frames (unbalanced bits)
SIL = g.lsb_bits([0x9E, 0x8D, 0x32, 0x88, 0x26, 0x1A, 0x3F, 0x61, 0xE8])
random.seed(7)
hdr = [0, 0, 0] + list(b"DIRECT  DIRECT  CQCQCQ  DS1CEC  ID51")
c = g.crc_x25(hdr); hdr += [c & 255, c >> 8]
blocks = []
t = "HELLO FROM DS1CEC   "
gps = b"$GPGGA,123519,3730.000,N,12700.000,E,1,08*47\r\nDS1CEC>API51,DSTAR*:!3730.00N/12700.00E>Test\r\n"
for rep in range(3):
    blocks += [[0x40 | n] + list(t[n * 5:n * 5 + 5].encode()) for n in range(4)]
    for i in range(0, 41, 5):
        part = hdr[i:i + 5]
        blocks.append([0x50 | len(part)] + part + [0x66] * (5 - len(part)))
    for i in range(0, len(gps), 5):
        part = list(gps[i:i + 5])
        blocks.append([0x30 | len(part)] + part + [0x66] * (5 - len(part)))
    blocks.append([0x81, 1, 2, 3, 4, 5])                          # an unknown type
x = [0x70, 0x4F, 0x93]
nsf = (len(blocks) + 9) // 10
bits = [] if late else [1, 0] * 32 + [1, 1, 1, 0, 1, 1, 0, 0, 1, 0, 1, 0, 0, 0, 0] + g.dstar_header()
start = len(bits)
for fr in range(nsf * 21):
    voice = list(SIL) if sil else [random.getrandbits(1) for _ in range(72)]
    k = fr % 21
    if k == 0:
        data = [0x55, 0x2D, 0x16]
    else:
        bi = (fr // 21) * 10 + (k - 1) // 2
        blk = blocks[bi] if bi < len(blocks) else [0x66] * 6
        half = blk[0:3] if (k - 1) % 2 == 0 else blk[3:6]
        data = [half[i] ^ x[i] for i in range(3)]
    bits += voice + g.lsb_bits(data)
if late:
    bits = bits[21 * 96 * 1 + 500:]                               # joined in the middle of the second superframe
bits += [1, 0] * 16 + [0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1]
nflip = 0
for i in range(start if not late else 0, len(bits)):
    if random.random() < ber: bits[i] ^= 1; nflip += 1
sig = g.noise(0.5) + g.shape_gmsk(bits) + g.noise(0.5)
k = 1.0 / 3000.0 * 0.7
with wave.open(out, "wb") as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(48000)
    w.writeframes(b"".join(struct.pack("<h", max(-32767, min(32767, int((v + random.gauss(0, 60)) * k * 32767)))) for v in sig))
print(out, "%d superframes, %d bits flipped" % (nsf, nflip))
