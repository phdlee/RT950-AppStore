# mkdict.py - the JSC word list of JS8Call (GPL-3.0) packed for the radio.
#   python -I mkdict.py <JS8Call source folder> [extra text files for the supplement ...]
# -> data/js8call.jsc, the separate data file (GPL-3.0) the user puts in disk0: "JSD2", N, supplement count, supplement offset,
#    the block index, the first N words (64 to a block, arithmetic coded with a letter model: the last letter and the class of
#    the one before), then the supplement (less common words that hams use): u32 number | length << 18 each, then their letters
# -> js8lib/js8_dictab.h (the letter model and the grid squares' fields only: no words)
import re, sys, math, os, collections
N = 51667                      # words with codes of up to 5 nibbles
BLK = 64
here = os.path.dirname(os.path.abspath(sys.argv[0])); root = os.path.dirname(here)
BS = chr(92)
def load(fn):
    t = open(fn, encoding='latin1').read(); t = t[t.index('[262144] = {'):]
    w = [''] * 262144
    for m in re.finditer('[{]"((?:[^"%s]|%s.)*)",%ss*(%sd+),%ss*(%sd+)[}]' % ((BS * 2,) * 2 + (BS,) * 4), t):
        s = re.sub('%s(.)' % (BS * 2), lambda q: q[1], m[1])
        if int(m[2]) == len(s) and not w[int(m[3])]: w[int(m[3])] = s
    return w
w = load(sys.argv[1] + '/JS8_JSC/JSC_map.cpp')
A = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'; END = 26; ESC = 27
# ---- the grid squares: 100 of a field in a row
G0 = 10144; fields = []
i = G0
while True:
    s = next((w[j] for j in range(i, i + 100) if len(w[j]) == 4), '')
    if not re.fullmatch('[A-R][A-R][0-9][0-9]', s): break
    for j in range(100):
        if w[i + j] and len(w[i + j]) == 4: assert w[i + j] == s[:2] + '%02d' % j, (i + j, w[i + j], s)
    fields.append(s[:2]); i += 100
G1 = i
print('grid squares', G0, G1, len(fields))
isgrid = lambda k: G0 <= k < G1
# ---- the letter model
W = [0] + [max(k, round(1.62 ** k / 1.6)) for k in range(1, 16)]
sy = lambda c: A.index(c) if c in A else ESC
def syms(x): return [sy(c) for c in x] + [END]
# tools/unused.txt: letter groups of the list ("RYWH") and late words that never came up in 22 million words of English text nor in names of places: left out,
# the radio shows ~ for them
UNUSED = set(open(here + '/unused.txt').read().split())
CLS = [0,1,2,3,4,1,1,1,5,1,1,3,1,1,0,1,0,3,2,2,0,0,1,1,1,0,6,1]          # A..Z, word end, other: merged with the least loss
cnt = [[0] * 28 for _ in range(7 * 28)]
words = [(k, x) for k, x in enumerate(w[:N]) if not isgrid(k)]
w[72] = '?'; w[81] = '@ALLCALL'; words = [(k, w[k]) for k, x in words]          # a control character; the other one has a wrong length in the source
for k in range(330, N):
    if not isgrid(k) and w[k] in UNUSED: w[k] = ''
words = [(k, w[k]) for k, x in words]
for k, x in words:
    a = b = END
    for s in syms(x): cnt[CLS[a] * 28 + b][s] += 1; a, b = b, s
q = []
for v in cnt:
    mx = max(v)
    q.append([0 if not c else max(1, min(range(1, 16), key=lambda z: abs(math.log(W[z] / W[15]) - math.log(c / mx)))) for c in v])
class Enc:
    def __init__(s): s.low = 0; s.rng = 0xFFFFFFFF; s.n = 0
    def put(s, cum, f, tot):
        r = s.rng // tot; s.low += r * cum; s.rng = r * f
        while s.rng < 1 << 24: s.rng <<= 8; s.low <<= 8; s.n += 1
    def end(s):                # the shortest bytes whatever follows
        bits = 32 + 8 * s.n
        for k in range(1, 5 + s.n + 1):
            sh = bits - 8 * k
            if sh < 0: break
            v = -(-s.low >> sh)
            if (v << sh) + (1 << sh) <= s.low + s.rng: return v.to_bytes(k, 'big')
        raise SystemExit('end')
blob = b''; off = []
for b0 in range(0, N, BLK):
    off.append(len(blob)); e = Enc(); any_ = False
    for k in range(b0, min(N, b0 + BLK)):
        if isgrid(k): continue
        any_ = True; a = b = END
        for c, s in zip(w[k] + '~', syms(w[k])):
            t = q[CLS[a] * 28 + b]; e.put(sum(W[z] for z in t[:s]), W[t[s]], sum(W[z] for z in t))
            if s == ESC: assert 32 <= ord(c) < 127; e.put(ord(c), 1, 128)
            a, b = b, s
    if any_: blob += e.end()
off.append(len(blob))
index = b''.join(o.to_bytes(3, 'little') for o in off)
blob += bytes(8)
# ---- the supplement
idx = {x: k for k, x in enumerate(w) if x}
mlen = max(map(len, idx))
def toks(t):
    for p in t.split(' '):
        while p:
            for n in range(min(mlen, len(p)), 0, -1):
                if p[:n] in idx: yield p[:n]; p = p[n:]; break
            else: p = p[1:]
HAM = open(here + '/hamwords.txt', encoding='utf8').read().upper()
score = collections.Counter()
for p in HAM.split():
    for x in toks(p):
        if idx[x] >= N: score[x] += 100
for fn in sys.argv[2:]:
    t = re.sub('[^A-Z0-9 .,?!+/-]', ' ', open(fn, encoding='utf8', errors='replace').read().upper())
    for x in toks(t):
        if idx[x] >= N and len(x) > 3: score[x] += 1
sup = sorted((idx[x], x) for x, c in score.most_common(1300) if c > 1)
txt = ''.join(x for _, x in sup)
print('supplement', len(sup), 'words', len(txt) + 4 * len(sup), 'bytes', [x for x, c in score.most_common(40)])
body = index + blob
supb = b''.join((k | len(x) << 18).to_bytes(4, 'little') for k, x in sup) + txt.encode('latin1')
os.makedirs(root + '/data', exist_ok=True)
open(root + '/data/js8call.jsc', 'wb').write(b'JSD2' + N.to_bytes(4, 'little') + len(sup).to_bytes(4, 'little') + (16 + len(body)).to_bytes(4, 'little') + body + supb)
print('js8call.jsc', 16 + len(body) + len(supb), 'bytes')
o = ['/* js8_dictab.h - made by tools/mkdict.py from the JSC word list of JS8Call: do not edit.', '   Only the letter model (how often a letter follows two others) and the grid fields; the words are in data/js8call.jsc */',
     '#define JS8_DN %du' % N, '#define JS8_DBLK %du' % BLK, '#define JS8_G0 %du' % G0, '#define JS8_G1 %du' % G1,
     'static const uint16_t JS8_DW[16] = { %s };' % ', '.join(map(str, W)),
     'static const char JS8_GF[] = "%s";' % ''.join(fields),
     'static const uint8_t JS8_DC[28] = { %s };' % ', '.join(map(str, CLS)), 'static const uint8_t JS8_DM[196][14] = {']
for v in q: o.append('    { ' + ', '.join('%d' % (v[j] | v[j + 1] << 4) for j in range(0, 28, 2)) + ' },')
o.append('};')
open(root + '/js8lib/js8_dictab.h', 'w', newline='\n').write('\n'.join(o) + '\n')
