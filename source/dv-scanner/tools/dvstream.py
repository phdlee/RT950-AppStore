"""dvstream.py - records the DV Scanner's raw receiver audio streamed over the programming cable (Dock DV_STREAM build) and writes
WAVs: name_24k.wav (as sampled) and name_48k.wav (for DSD-FME: dsd-fme -i name_48k.wav).
   python dvstream.py COM55 out 60          (seconds; start it, then open DV Scanner on the radio)
Frames: A5 5A seq_lo seq_hi rssi/2 drops + 2048 bytes (int8, 16 ADC counts per step)."""
import struct, sys, time, wave
import serial

port, name, secs = sys.argv[1], sys.argv[2], float(sys.argv[3])
s = serial.Serial(port, 921600, timeout=0.2)
buf = bytearray(); blocks = {}; rssi = {}; cfg = {}
t_end = time.time() + secs
print("recording %s for %.0f s (open DV Scanner now)" % (port, secs), flush=True)
while time.time() < t_end:
    buf += s.read(8192)
    while True:
        i = buf.find(b"\xA5\x5A")
        if i < 0: buf = buf[-1:]; break
        if len(buf) < i + 6 + 2048: buf = buf[i:]; break
        seq = buf[i + 2] | (buf[i + 3] << 8)
        blocks[seq] = bytes(buf[i + 6:i + 6 + 2048]); rssi[seq] = buf[i + 4] * 2; cfg[seq] = buf[i + 5]
        buf = buf[i + 6 + 2048:]
    if blocks and int(time.time() * 2) % 10 == 0: print("\r%d blocks, rssi %d   " % (len(blocks), rssi[max(blocks)]), end="", flush=True)
s.close()
print()
if not blocks: print("nothing received"); sys.exit(1)
seqs = sorted(blocks); first = seqs[0]
# sequence numbers are 16 bit: unwrap
order = []; prev = None; base = 0
for k in [x for x in blocks]: pass
pcm = bytearray(); missing = 0
last = first
for q in range(len(seqs)):
    pass
expect = first
out = []
for sq in seqs:
    while expect < sq: out.append(b"\x00" * 2048); missing += 1; expect += 1
    out.append(blocks[sq]); expect = sq + 1
raw = b"".join(out)
s16 = [((b - 256 if b > 127 else b) * 256) for b in raw]
with wave.open(name + "_24k.wav", "wb") as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(24000)
    w.writeframes(struct.pack("<%dh" % len(s16), *s16))
s48 = []
for i in range(len(s16)):
    a = s16[i]; b = s16[i + 1] if i + 1 < len(s16) else a
    s48 += [a, (a + b) // 2]
with wave.open(name + "_48k.wav", "wb") as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(48000)
    w.writeframes(struct.pack("<%dh" % len(s48), *s48))
print("%d blocks (%.1f s), %d missing; rssi max %d -> %s_24k.wav, %s_48k.wav" % (len(seqs), len(raw) / 24000.0, missing, max(rssi.values()), name, name))

# per audio path setting (the Dock's field test cycles them every 15 s): name_cN_48k.wav
CFG1 = ["2B=0700 48=B3B7", "2B=0000 48=B3B7", "2B=0400 48=B3B7", "2B=0600 48=B3B7", "2B=0700 48=B20F", "2B=0000 48=B20F", "2B=0400 48=B20F", "2B=0600 48=B20F"]
CFG2 = ["28=0A00 (DCC HPF1 101, as now)", "28=0000 (DCC HPF1 bypassed)", "28=0200 (DCC HPF1 001)", "28=0000 + AFC on"]   # work30 (DV_STREAM_CYCLE=2)
CFG = CFG2 if "--cycle1" not in sys.argv else CFG1
for c in sorted(set(cfg.values())):
    raw = b"".join(blocks[q] for q in seqs if cfg[q] == c)
    v = [((b - 256 if b > 127 else b) * 256) for b in raw]
    v48 = []
    for i in range(len(v)):
        a = v[i]; b = v[i + 1] if i + 1 < len(v) else a
        v48 += [a, (a + b) // 2]
    with wave.open("%s_c%d_48k.wav" % (name, c), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(48000)
        w.writeframes(struct.pack("<%dh" % len(v48), *v48))
    print("  cfg %d (%s): %.1f s -> %s_c%d_48k.wav" % (c, CFG[c] if c < 8 else "?", len(raw) / 24000.0, name, c))
