# js8ref.py - an independent copy of JS8Call's message packing (Varicode.cpp, JSC.cpp) in Python, read from the JS8Call source itself.
# Used only to check js8_msg.c / js8_dict.c.  GPL-3.0.   python -I js8ref.py <JS8Call source> <js8msg.exe> <jsc.bin>
import re, sys, random, subprocess
SRC = sys.argv[1]; V = open(SRC + '/JS8_Main/Varicode.cpp', encoding='utf8').read(); BS = chr(92)
def jsmap():
    t = open(SRC + '/JS8_JSC/JSC_map.cpp', encoding='latin1').read(); t = t[t.index('[262144] = {'):]; w = {}
    for m in re.finditer(r'\{"((?:[^"\\]|\\.)*)",\s*(\d+),\s*(\d+)\}', t): w.setdefault(int(m[3]), re.sub(r'\\(.)', r'\1', m[1]))
    return w
M = jsmap(); W = {}
for k in sorted(M, reverse=True): W[M[k]] = k
BASE = 37 * 36 * 10 * 27 ** 3
GRP = {a: BASE + int(b) for a, b in re.findall(r'\{"([^"]+)",\s*nbasecall \+ (\d+)\}', V)}
t = V[V.index('directed_cmds = {'):V.index('allowed_cmds')]
CMD = [(a, int(b)) for a, b in re.findall(r'\{"([^"]+)",\s*(-?\d+)\s*\}', t)]
CMDN = dict(CMD); CMDK = {}
for a, b in sorted(CMD): CMDK.setdefault(b, a)                     # QMap::key: the first in key order
HUFF = dict((a.replace(BS, ''), b) for a, b in re.findall(r'\{"(\\?.)", "([01]+)"\}', V[V.index('hufftable = {'):V.index('QChar ESC')]))
AN = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ /@'; B41 = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-./?'
bits = lambda v, n: format(v, '0%db' % n)
def code(i, sep):
    o = bits((i % 7) * 2 + sep, 5); x = i // 7
    while x: x -= 1; o = bits(x % 9 + 7, 4) + o; x //= 9
    return o
def compress(t):
    out = []; ws = t.split(' ')
    for i, w in enumerate(ws):
        last = i == len(ws) - 1; sp = False
        if not w and not last: w = ' '; sp = True
        while w:
            n = next((n for n in range(min(40, len(w)), 0, -1) if w[:n] in W), 0)
            if not n: break
            k = W[w[:n]]; w = w[n:]; app = not w and not sp and not last
            out.append((code(k, int(app)), n + app))
    return out
def decompress(b):
    o = ''; by = []; sep = []; i = 0
    while i + 4 <= len(b):
        v = int(b[i:i + 4], 2); by.append(v); i += 4
        if v < 7:
            if i < len(b) and b[i] == '1': sep.append(len(by) - 1)
            i += 1
    s = 0; base = [0]
    for k in range(8): base.append(base[-1] + 7 * 9 ** k)
    while s < len(by):
        k = j = 0
        while s + k < len(by) and by[s + k] >= 7: j = j * 9 + by[s + k] - 7; k += 1
        if s + k >= len(by): break
        j = j * 7 + by[s + k] + base[k]
        if j >= 262144: break
        o += M.get(j, '') + (' ' if s + k in sep else ''); s += k + 1
    return o
def pad(b): return b + '0' + '1' * (71 - len(b))
def datf(t, fast):
    def fill(pre, it):
        b = pre; n = 0
        for c, k in it:
            if len(b) + len(c) >= 72: break
            b += c; n += k
        return pad(b), n
    c = fill('' if fast else '11', compress(t))
    if not fast and all(x in HUFF for x in t):
        h = fill('10', [(HUFF[x], 1) for x in t])
        if h[1] > c[1]: return h
    return c
def undata(b, fast):
    n = b.rindex('0')
    if fast: return decompress(b[:n])
    z = b[2:n]
    if b[1] == '1': return decompress(z)
    inv = {v: k for k, v in HUFF.items()}; o = ''; k = ''
    for c in z:
        k += c
        if k in inv: o += inv[k]; k = ''
    return o
def call28(c):
    if c in GRP: return GRP[c], 0
    p = c.endswith('/P')
    if p: c = c[:-2]
    if c.startswith('3DA0'): c = '3D0' + c[4:]
    if re.match('3X[A-Z]', c): c = 'Q' + c[2:]
    if not 2 <= len(c) <= 6: return 0, p
    r = [c] + {2: [' ' + c + '   '], 3: [' ' + c + '  ', c + '   '], 4: [' ' + c + ' ', c + '  '], 5: [' ' + c, c + ' ']}.get(len(c), [])
    g = [m[0] for m in (re.search('[0-9A-Z ][0-9A-Z][0-9][A-Z ][A-Z ][A-Z ]', x) for x in r) if m]
    if not g: return 0, p
    g = g[-1]; v = AN.index(g[0]); v = 36 * v + AN.index(g[1]); v = 10 * v + AN.index(g[2])
    for x in g[3:]: v = 27 * v + AN.index(x) - 10
    return v, p
def un28(v, p):
    for k, x in GRP.items():
        if x == v: return k
    w = ''
    for _ in range(3): w = AN[v % 27 + 10] + w; v //= 27
    w = AN[v % 10] + w; v //= 10; w = AN[v % 36] + w; w = AN[v // 36] + w
    if w.startswith('3D0'): w = '3DA0' + w[3:]
    if re.match('Q[A-Z]', w): w = '3X' + w[1:]
    return w.strip() + ('/P' if p else '')
def call50(c):
    if len(c) > 3 and c[3] != '/': c = c[:3] + ' ' + c[3:]
    if len(c) > 7 and c[7] != '/': c = c[:7] + ' ' + c[7:]
    c = c.ljust(11); v = 0
    for i, x in enumerate(c[:11]): v = v * 2 + (x == '/') if i in (3, 7) else v * 38 + AN.index(x)
    return v
def un50(v):
    w = ''
    for i in range(10, -1, -1):
        if i in (3, 7): w = (' ', '/')[v % 2] + w; v //= 2
        elif i: w = AN[v % 38] + w; v //= 38
        else: w = AN[v % 39] + w
    return w.replace(' ', '')
BASEC = re.compile('([0-9A-Z])?([0-9A-Z])([0-9])([A-Z])?([A-Z])?([A-Z])?(/P)?')
def compound(c): return c not in GRP and not BASEC.fullmatch(c) and ('/' in c or c[0] == '@' or len(c) > 2)
def grid15(g):
    lon = 180 - 20 * (ord(g[0]) - 65) - 2 * int(g[2]) - 5 * 12.5 / 60; lat = -90 + 10 * (ord(g[1]) - 65) + int(g[3]) + 2.5 * 12.5 / 60
    return (int(lon) + 180) // 2 * 180 + int(lat + 90)
def ungrid(v):
    if v > 32400: return ''
    lat = v % 180 - 90; lon = v // 180 * 2 - 180 + 2
    if lon > 180: lon -= 360
    n = int(60.0 * (180.0 - lon) / 5); a = n // 240; b = (n - 240 * a) // 24; m = int(60.0 * (lat + 90) / 2.5); c = m // 240; d = (m - 240 * c) // 24
    return chr(65 + a) + chr(65 + c) + str(b) + str(d)
def kermit(s):
    c = 0
    for x in s.encode():
        c ^= x
        for _ in range(8): c = c >> 1 ^ 0x8408 if c & 1 else c >> 1
    return B41[c // 1681] + B41[c // 41 % 41] + B41[c % 41]
pv = lambda n: V[V.index('QString ' + n):]
DRE = re.compile(r"^(?P<callsign>[@]?[A-Z0-9/]+)(?P<cmd>\s?(?:AGN[?]|QSL[?]|HW CPY[?]|MSG TO[:]|SNR[?]|INFO[?]|GRID[?]|STATUS[?]|QUERY MSGS[?]|HEARING[?]|(?:(?:STATUS|HEARING|QUERY CALL|QUERY MSGS|QUERY|CMD|MSG|NACK|ACK|73|YES|NO|HEARTBEAT SNR|SNR|QSL|RR|SK|FB|INFO|GRID|DIT DIT)(?=[ ]|$))|[?> ]))?(?P<num>(?<=SNR)\s?[-+]?(?:3[01]|[0-2]?[0-9]))?")
HRE = re.compile(r"^\s*(?P<callsign>[@](?:ALLCALL|HB)\s+)?(?P<type>CQ CQ CQ|CQ DX|CQ QRP|CQ CONTEST|CQ FIELD|CQ FD|CQ CQ|CQ|HB|HEARTBEAT(?!\s+SNR))(?:\s(?P<grid>[A-R]{2}[0-9]{2}))?\b")
CQS = ['CQ CQ CQ', 'CQ DX', 'CQ QRP', 'CQ CONTEST', 'CQ FIELD', 'CQ FD', 'CQ CQ', 'CQ']
def cmpf(kind, call, num, b3=0): return bits(kind, 3) + bits(call50(call), 50) + bits(num, 16) + bits(b3, 3)
def build(my, grid, sel, line, fast):
    out = []
    if sel and not line.startswith(sel): line = sel + ' ' + line
    d = dat = False
    while line:
        h = HRE.match(line); m = DRE.match(line)
        dirok = m and m['cmd'] and m['callsign'] != my and (m['callsign'] in GRP or BASEC.fullmatch(m['callsign']) or compound(m['callsign'])) and re.search('[0-9][A-Z]|[A-Z][0-9]|@', m['callsign'])
        if not out and not sel and not dirok and not h and my not in line: line = my + ': ' + line
        if not d and not dat and h:
            cq = h['type'].startswith('CQ'); g = grid15(h['grid']) if h['grid'] else 32767
            out.append((cmpf(0, my, g | (32768 if cq else 0), CQS.index(h['type']) if cq else 0), 0)); line = line[h.end():]
        elif not d and not dat and dirok:
            d = True; to = m['callsign']; cmd = m['cmd']; c = CMDN.get(cmd, CMDN.get(cmd.strip())); num = m['num']; n = min(31, max(-30, int(num))) + 31 if num else 0
            if compound(my) or compound(to):
                out.append((cmpf(1, my, grid15(grid)), 0)); out.append((cmpf(2, to, 32410 + ((128 | n) if c == 25 else (192 | n) if c == 29 else c)), 0))
            else:
                a, p = call28(my); b, q = call28(to); out.append((bits(3, 3) + bits(a, 28) + bits(b, 28) + bits(c, 5) + str(int(p)) + str(int(q)) + bits(n, 6), 0))
            line = line[m.end():]
            if c in (5, 9, 10, 11, 12, 13, 15, 24) and line:
                line = line.lstrip()
                if c != 15: line += ' ' + kermit(line)
        else:
            b, n = datf(line, fast); dat = True
            if not n: return None
            out.append((b, 4 if fast else 0)); line = line[n:]
    out[0] = (out[0][0], out[0][1] | 1); out[-1] = (out[-1][0], out[-1][1] | 2)
    return out
def unpack(b, ty):
    if ty & 4: return ('data', undata(b, 1))
    k = int(b[:3], 2)
    if k >= 4: return ('data', undata(b, 0))
    if k == 3:
        x = int(b[66:], 2)
        return ('dir', un28(int(b[3:31], 2), b[64] == '1'), un28(int(b[31:59], 2), b[65] == '1'), int(b[59:64], 2), x - 31 if x else -99)
    c = un50(int(b[3:53], 2)); v = int(b[53:69], 2)
    if k == 0: return ('cq' if v >> 15 else 'hb', c, ungrid(v & 32767), int(b[69:], 2))
    if k == 1: return ('call', c, ungrid(v) if v <= 32400 else '')
    if 32410 <= v < 32767:
        v -= 32410; return ('cdir', c, (29 if v & 64 else 25) if v & 128 else v, (v & 63) - 31 if v & 128 else -99)
    return ('cdir', c, -1, -99)
# ---------------- the test
if __name__ == '__main__':
    random.seed(7)
    calls = ['KD8CEC', 'HL1ABC', 'K1A', 'W1AW', 'VK3XYZ', 'DL2DEF', '3DA0AB', '3XY1T', 'JA1QQQ/P', '2E0ABC', 'VE3/LB9YHX', 'KN4CRD/QRP', 'DL/HL2XYZ', 'G4A', '@ALLCALL', '@POTA', '@KOREA', '@DX/AS', 'PJ4/K1ABC', 'HL5FTJ', 'ZL1B', '4X4AA', 'EA8/DL1ABC']
    texts = ['HELLO THANKS FOR THE CALL', 'NAME IS DUKSU QTH DAEJEON KOREA', 'RIG IS RT950 PRO 10W ANT IS YAGI. HOW COPY?', 'SNR?', 'SNR -12', 'SNR +05', 'HEARTBEAT SNR -20', 'GRID?', 'GRID PM36', 'INFO?', 'INFO RT950 PRO 10W YAGI',
             'STATUS?', 'HEARING?', 'HEARING KD8CEC W1AW', 'MSG HELLO THIS IS A MESSAGE', 'MSG TO:W1AW HELLO', 'QUERY MSGS', 'QUERY CALL W1AW?', 'ACK', 'NACK', '73', '73 TNX FER QSO', 'FB THANKS JOHN', 'SK', 'RR', 'QSL?', 'QSL', 'YES', 'NO', 'AGN?', 'HW CPY?', 'DIT DIT',
             'GM JOHN, WX HERE IS SUNNY 22C.', 'A', 'OK (TEST) 1/2 = "0.5"; #4 & MORE!', 'XQZWJ KKVX PQZ7', 'TEST PM36 EM37 BO60 AO00 RP99', 'THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG 0123456789', "I'M ON 10M, YOU'RE 5-9 + STRONG", 'CMD TEST', '>W1AW HELLO', 'QUERY MSG 5']
    lead = ['CQ CQ CQ PM36', 'CQ DX EM37', 'CQ', 'HB PM36', 'HB', 'CQ QRP RA00', 'CQ CONTEST AR99', 'CQ FD JJ00', 'GOOD MORNING ALL', 'W1AW HELLO BOB', '@ALLCALL SNR?', '@POTA HELLO FROM K-1234']
    ws = [M[i] for i in random.sample(range(637, 51667), 3000) if M.get(i, '').isalpha()]
    cases = [(random.randrange(3), random.choice(calls[:14]), 'PM36', c, t) for t in texts for c in random.sample(calls, 5)] + [(m, my, 'EM37', '', t) for t in lead for m in (0, 1) for my in ('KD8CEC', 'VE3/LB9YHX')]
    cases += [(random.randrange(3), 'KD8CEC', 'EM37', random.choice(calls), ' '.join(random.choice(ws) for _ in range(random.randrange(1, 9)))) for _ in range(400)]
    cases = [c for c in cases if c[1] != c[3] and len(c[4]) < 80]
    def run(lines): return subprocess.run([sys.argv[2], sys.argv[3]], input='\n'.join(lines) + '\n', capture_output=True, text=True, encoding='latin1').stdout.split('\n')
    tob = lambda h: bits(int(h, 16), 72); toh = lambda b: '%018x' % int(b, 2)
    a = run(['E\t%d\t%s\t%s\t%s\t%s' % c for c in cases]); bad = 0; nc = nr = same = 0
    KIND = {1: 'hb', 2: 'cq', 3: 'call', 4: 'cdir', 5: 'dir', 6: 'data'}
    def view(fr): return [unpack(b, t) for b, t in fr]
    def flat(v): return [x for x in v if x[0] != 'data'], ''.join(x[1] for x in v if x[0] == 'data')
    dl = []; dr = []
    for c, r in zip(cases, a):
        ref = build(c[1], c[2], c[3], c[4], c[0] > 0)
        if r == '-': bad += 1; print('REFUSED', c); continue
        fr = [(tob(x.split(':')[0]), int(x.split(':')[1])) for x in r.split()]
        if not fr: bad += 1; print('EMPTY', c); continue
        mine, theirs = flat(view(fr)), flat(view(ref)); nc += len(fr); nr += len(ref); same += fr == ref
        if mine != theirs or fr[0][1] & 1 == 0 or fr[-1][1] & 2 == 0: bad += 1; print('DIFF', c, mine, theirs)
        for b, t in fr + ref: dl.append('D\t%s\t%d' % (toh(b), t)); dr.append(unpack(b, t))
    print('encode: %d texts, %d wrong, frames %d (JS8Call %d), %d the same bit for bit' % (len(cases), bad, nc, nr, same))
    w = 0; unk = 0
    for q, r, l in zip(run(dl), dr, dl):
        k, fr, to, cmd, num, g, t, cq = q.split('\t'); k = KIND[int(k)]
        mine = ('data', t) if k == 'data' else (k, fr, to, int(cmd), int(num)) if k == 'dir' else (k, fr, g, int(cq)) if k in ('cq', 'hb') else (k, fr, g) if k == 'call' else (k, to, int(cmd), int(num))
        if mine != r:
            if k == 'data' and '~' in t: unk += 1
            else: w += 1; print('DEC', l, mine, r)
    print('decode: %d frames, %d wrong, %d with a word that is not in the radio' % (len(dl), w, unk))
