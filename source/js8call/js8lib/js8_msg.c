/* js8_msg.c - see js8_msg.h (GPL-3.0) */
#include "js8_msg.h"
#include <string.h>

static const char AN[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ /@";
static const char B41[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-./?";
#define NBASE  262177560u                                     /* 37 * 36 * 10 * 27 * 27 * 27 */
#define NGRID  32400u
#define NUSER  (NGRID + 10u)
#define NMAXG  32767u

static const char *const CMD[32] = { "SNR?", "DIT DIT", "NACK", "HEARING?", "GRID?", ">", "STATUS?", "STATUS", "HEARING", "MSG", "MSG TO:", "QUERY", "QUERY MSGS", "QUERY CALL",
    "ACK", "GRID", "INFO?", "INFO", "FB", "HW CPY?", "SK", "RR", "QSL?", "QSL", "CMD", "SNR", "NO", "YES", "73", "HEARTBEAT SNR", "AGN?", "" };
static const char *const CQ[8] = { "CQ CQ CQ", "CQ DX", "CQ QRP", "CQ CONTEST", "CQ FIELD", "CQ FD", "CQ CQ", "CQ" };
/* NBASE + 1 .. */
static const char GROUPS[] = "<....>\0@ALLCALL\0@JS8NET\0@DX/NA\0@DX/SA\0@DX/EU\0@DX/AS\0@DX/AF\0@DX/OC\0@DX/AN\0@REGION/1\0@REGION/2\0@REGION/3\0"
    "@GROUP/0\0@GROUP/1\0@GROUP/2\0@GROUP/3\0@GROUP/4\0@GROUP/5\0@GROUP/6\0@GROUP/7\0@GROUP/8\0@GROUP/9\0@COMMAND\0@CONTROL\0@NET\0@NTS\0"
    "@RESERVE/0\0@RESERVE/1\0@RESERVE/2\0@RESERVE/3\0@RESERVE/4\0@APRSIS\0@RAGCHEW\0@JS8\0@EMCOMM\0@ARES\0@MARS\0@AMRRON\0@RACES\0@RAYNET\0@RADAR\0"
    "@SKYWARN\0@CQ\0@HB\0@QSO\0@QSOPARTY\0@CONTEST\0@FIELDDAY\0@SOTA\0@IOTA\0@POTA\0@QRP\0@QRO\0";

const char *js8_cmd_text(int c) { return c < 0 || c > 31 ? "" : CMD[c]; }
const char *js8_cq_text(int c) { return CQ[c & 7]; }
bool js8_cmd_checked(int c) { return c == 5 || (c >= 9 && c <= 13) || c == 24; }

/* ---------------- bits ---------------- */
static uint64_t get(const uint8_t *b, int at, int n) { uint64_t v = 0; for (; n > 0; n--, at++) v = v << 1 | ((b[at >> 3] >> (7 - (at & 7))) & 1u); return v; }
static void put(uint8_t *b, int at, int n, uint64_t v)
{
    for (int i = at + n - 1; i >= at; i--, v >>= 1) { uint8_t m = (uint8_t)(0x80u >> (i & 7)); b[i >> 3] = (uint8_t)(v & 1u ? b[i >> 3] | m : b[i >> 3] & ~m); }
}
static int an(char c) { const char *p = c ? strchr(AN, c) : 0; return p ? (int)(p - AN) : -1; }
static bool dig(char c) { return c >= '0' && c <= '9'; }
static bool let(char c) { return c >= 'A' && c <= 'Z'; }
static void squeeze(char *s) { char *d = s; for (; *s; s++) if (*s != ' ') *d++ = *s; *d = 0; }

/* ---------------- calls ---------------- */
static uint32_t call28(const char *c, bool *port)             /* 0 = does not fit */
{
    uint32_t k = NBASE + 1u;
    for (const char *g = GROUPS; *g; g += strlen(g) + 1, k++) if (!strcmp(g, c)) return k;
    char s[10]; int n = (int)strlen(c);
    if (n < 2 || n > 9) return 0;
    strcpy(s, c);
    if (n > 2 && !strcmp(s + n - 2, "/P")) { s[n - 2] = 0; *port = true; }
    if (!strncmp(s, "3DA0", 4)) memmove(s + 2, s + 3, strlen(s + 3) + 1), s[2] = '0';
    if (s[0] == '3' && s[1] == 'X' && let(s[2])) { s[0] = 'Q'; memmove(s + 1, s + 2, strlen(s + 2) + 1); }
    n = (int)strlen(s);
    if (n < 2 || n > 6) return 0;
    for (int lead = 0; lead < 2; lead++) {         /* the digit is the third sign: "K1ABC" gets a space in front */
        char w[7]; memset(w, ' ', 6); w[6] = 0;
        if (n + lead > 6) break;
        memcpy(w + lead, s, (size_t)n);
        bool ok = (w[0] == ' ' || dig(w[0]) || let(w[0])) && (dig(w[1]) || let(w[1])) && dig(w[2]);
        for (int i = 3; i < 6; i++) if (w[i] != ' ' && !let(w[i])) ok = false;
        if (!ok) continue;
        uint32_t v = (uint32_t)an(w[0]); v = 36u * v + (uint32_t)an(w[1]); v = 10u * v + (uint32_t)an(w[2]);
        for (int i = 3; i < 6; i++) v = 27u * v + (uint32_t)an(w[i]) - 10u;
        return v;
    }
    return 0;
}
static void uncall28(uint32_t v, bool port, char *o)          /* o[13] */
{
    if (v > NBASE) {
        uint32_t k = NBASE + 1u;
        for (const char *g = GROUPS; *g; g += strlen(g) + 1, k++) if (k == v) { strcpy(o, g); return; }
        strcpy(o, "?"); return;
    }
    char w[8]; w[6] = 0;
    for (int i = 5; i > 2; i--) { w[i] = AN[v % 27u + 10u]; v /= 27u; }
    w[2] = AN[v % 10u]; v /= 10u; w[1] = AN[v % 36u]; v /= 36u; w[0] = AN[v < 37u ? v : 36u];
    squeeze(w);
    if (!strncmp(w, "3D0", 3)) { strcpy(o, "3DA0"); strcat(o, w + 3); }
    else if (w[0] == 'Q' && let(w[1])) { strcpy(o, "3X"); strcat(o, w + 1); }
    else strcpy(o, w);
    if (port) strcat(o, "/P");
}
static uint64_t call50(const char *c)
{
    char w[12]; int n = 0;
    for (; *c && n < 11; c++) {
        if (n == 3 || n == 7) { if (*c == '/') { w[n++] = '/'; continue; } w[n++] = ' '; }
        if (n < 11) { if (an(*c) < 0 || (*c == '@' && n)) return 0; w[n++] = *c; }
    }
    if (*c) return 0;
    while (n < 11) w[n++] = ' ';
    uint64_t v = (uint64_t)an(w[0]);
    for (int i = 1; i < 11; i++) v = i == 3 || i == 7 ? v * 2u + (w[i] == '/') : v * 38u + (uint64_t)an(w[i]);
    return v;
}
static void uncall50(uint64_t v, char *o)
{
    char w[12]; w[11] = 0;
    for (int i = 10; i > 0; i--) {
        if (i == 3 || i == 7) { w[i] = v & 1u ? '/' : ' '; v /= 2u; } else { w[i] = AN[v % 38u]; v /= 38u; }
    }
    w[0] = AN[v % 39u];
    squeeze(w); strcpy(o, w);
}
/* 0 = not a call, 1 = fits 28 bits, 2 = compound: needs its own frame */
static int call_kind(const char *c)
{
    bool p = false; uint32_t v = call28(c, &p); int n = (int)strlen(c), sl = 0; bool mix = false;
    for (int i = 0; i < n; i++) { if (c[i] == '/') sl++; if (i && ((dig(c[i]) && let(c[i - 1])) || (let(c[i]) && dig(c[i - 1])))) mix = true; if (!dig(c[i]) && !let(c[i]) && c[i] != '/' && !(c[i] == '@' && !i)) return 0; }
    if (v > NBASE) return v == NBASE + 1u ? 0 : 1;
    if (v) return n > 2 && mix ? (c[0] == '3' && (c[1] == 'X' || !strncmp(c, "3DA0", 4)) && let(c[2]) ? 2 : 1) : 0;    /* JS8Call sends 3DA0.. and 3X.. as long calls */
    if (n - sl > 9 || n > 11 || n < 3 || !call50(c)) return 0;
    return sl || c[0] == '@' || mix ? 2 : 0;
}
bool js8_valid_call(const char *c) { return call_kind(c) != 0; }

/* ---------------- grid squares, commands, checksum ---------------- */
static bool is_grid(const char *g) { return g[0] >= 'A' && g[0] <= 'R' && g[1] >= 'A' && g[1] <= 'R' && dig(g[2]) && dig(g[3]); }
static uint32_t grid15(const char *g)
{
    if (!g || strlen(g) < 4 || !is_grid(g)) return NMAXG;
    uint32_t lon = (uint32_t)(g[0] - 'A') * 10u + (uint32_t)(g[2] - '0'), lat = (uint32_t)(g[1] - 'A') * 10u + (uint32_t)(g[3] - '0');
    return (179u - lon) * 180u + lat;
}
static void ungrid15(uint32_t v, char *o)
{
    o[0] = 0;
    if (v >= NGRID) return;
    uint32_t lat = v % 180u, lon = 179u - v / 180u;
    o[0] = (char)('A' + lon / 10u); o[1] = (char)('A' + lat / 10u); o[2] = (char)('0' + lon % 10u); o[3] = (char)('0' + lat % 10u); o[4] = 0;
}
static void sum3(const char *t, int n, char o[4])              /* CRC-16 KERMIT in base 41 */
{
    uint16_t c = 0;
    for (int i = 0; i < n; i++) { c ^= (uint8_t)t[i]; for (int k = 0; k < 8; k++) c = (uint16_t)(c & 1u ? c >> 1 ^ 0x8408u : c >> 1); }
    o[0] = B41[c / 1681u]; o[1] = B41[c / 41u % 41u]; o[2] = B41[c % 41u]; o[3] = 0;
}
bool js8_checksum(char *t)
{
    int n = (int)strlen(t); char s[4];
    while (n && t[n - 1] == ' ') n--;
    if (n < 4 || t[n - 4] != ' ') return false;
    for (int k = 0; k < 2; k++) {                              /* the sender's text may have a space in front */
        int a = k; while (k && t[a - 1] == ' ' && t[a] == ' ') a++;
        if (k && t[0] != ' ') break;
        sum3(t + a, n - 4 - a, s);
        if (!memcmp(s, t + n - 3, 3)) { t[n - 4] = 0; return true; }
    }
    return false;
}

/* ---------------- data frames ---------------- */
static const char HC[] = " ETAOINSHRDLCUMWFGYPB.VK-+?!\"X0J1Q2Z3549867/";
static const char *const HB[] = { "01", "100", "1101", "0011", "11111", "11100", "10111", "10100", "00011", "00000", "111011", "110011", "110001", "101101", "101011", "001011",
    "001001", "000101", "000011", "1111011", "1111001", "1110100", "1100101", "1100100", "1100001", "1100000", "1011001", "1011000", "1010101", "1010100", "0010101", "0010100",
    "0010001", "0010000", "0001001", "0001000", "0000101", "0000100", "11110101", "11110100", "11110001", "11110000", "11101011", "11101010" };
static int huff(char c) { const char *p = c ? strchr(HC, c) : 0; return p ? (int)(p - HC) : -1; }

static void add(char *o, int *n, const char *w) { while (*w && *n < JS8_DTXT - 1) o[(*n)++] = *w++; o[*n] = 0; }
static void data_text(const js8_frame_t *f, char *o)
{
    const uint8_t *b = f->b; int at = 0, e = 71, n = 0; bool jsc = true;
    o[0] = 0;
    while (e > 0 && get(b, e, 1)) e--;                         /* the padding: 0 1 1 1 .. */
    if (!(f->type & JS8_T_DATA)) { at = 2; jsc = get(b, 1, 1) != 0; }
    if (!jsc) {
        while (at < e) {
            int k = 0, l = 0;
            for (; HC[k]; k++) { l = (int)strlen(HB[k]); if (at + l > e) continue; int i = 0; while (i < l && (char)('0' + get(b, at + i, 1)) == HB[k][i]) i++; if (i == l) break; }
            if (!HC[k]) break;
            char c[2] = { HC[k], 0 }; add(o, &n, c); at += l;
        }
        return;
    }
    while (at + 4 <= e) {
        uint32_t j = 0, base = 0, sz = 7, v; bool sp = false;
        for (;;) {
            if (at + 4 > e) return;
            v = (uint32_t)get(b, at, 4); at += 4;
            if (v < 7u) break;
            j = j * 9u + v - 7u; base += sz; sz *= 9u;
            if (j > 262144u) return;
        }
        if (at < e) sp = get(b, at, 1) != 0;
        at++;
        j = j * 7u + v + base;
        if (j >= 262144u) return;
        char w[32];
        add(o, &n, js8_dict_word(j, w) ? w : "~");             /* ~ = a rare word that the radio does not have */
        if (sp) add(o, &n, " ");
    }
}

static const char SINGLE[] = "ETAOINSHRDLCUMWFGYPB,.VK-+\"?!'X)(0J1Q=2:Z3549867";      /* the numbers 0.. of the word list */
static int jsc_len(uint32_t i) { int n = 5; uint32_t sz = 7; while (i >= sz) { i -= sz; sz *= 9u; n += 4; } return n; }
static int jsc_put(uint8_t *b, int at, uint32_t i, bool sp)
{
    uint8_t q[8]; int n = 0;
    uint32_t x = i / 7u;
    put(b, at + jsc_len(i) - 5, 5, (i % 7u) << 1 | sp);
    while (x) { x--; q[n++] = (uint8_t)(x % 9u + 7u); x /= 9u; }
    for (; n; at += 4) put(b, at, 4, q[--n]);
    return jsc_len(i);
}
/* one data frame from t[p..]: the words that take the fewest bits to get as far as possible. Returns the signs used */
static int data_frame(const js8_find_t *f, int p, js8_frame_t *o, int mode)
{
    uint8_t cost[JS8_TXMAX + 1], len[JS8_TXMAX + 1]; int room = mode == JS8_NORMAL ? 69 : 71, best = p, h = p, hb = 0;
    memset(cost, 255, sizeof cost); cost[p] = 0;
    for (int i = p; i < f->n; i++) {
        if (cost[i] == 255) continue;
        uint32_t m = f->m[i]; int L = (int)(m >> 18);
        if (!L) continue;
        for (int k = 0; k < 2; k++) {                          /* the longest word, or the single sign */
            uint32_t id = m & 0x3FFFFu; int l = L;
            if (k) { if (L == 1) break; const char *q = strchr(SINGLE, f->t[i]); if (!q) break; id = (uint32_t)(q - SINGLE); l = 1; }
            int e = i + l;
            if (f->t[e] == ' ' && f->t[i] != ' ') e++;         /* the space after a word is free */
            int c = cost[i] + jsc_len(id);
            if (c <= room && c < cost[e]) { cost[e] = (uint8_t)c; len[e] = (uint8_t)(e - i); if (e > best) best = e; }
        }
    }
    if (mode == JS8_NORMAL) while (h < f->n) { int k = huff(f->t[h]); if (k < 0) { h = p; break; } int l = (int)strlen(HB[k]); if (hb + l > room) break; hb += l; h++; }
    for (int i = p; i < f->n && h > p; i++) if (huff(f->t[i]) < 0) h = p;         /* JS8Call: only texts that fit as a whole */
    memset(o, 0xFF, sizeof *o); o->type = mode == JS8_NORMAL ? 0 : JS8_T_DATA;
    int at = 0;
    if (h > best) {
        put(o->b, 0, 2, 2); at = 2;
        for (int i = p; i < h; i++) for (const char *s = HB[huff(f->t[i])]; *s; s++) put(o->b, at++, 1, (uint64_t)(*s - '0'));
        best = h;
    } else if (best > p) {
        uint8_t cut[16]; int n = 0;
        for (int e = best; e > p; e -= len[e]) cut[n++] = len[e];
        if (mode == JS8_NORMAL) { put(o->b, 0, 2, 3); at = 2; }
        for (int i = p; n; ) {
            int l = cut[--n]; bool sp = l > 1 && f->t[i + l - 1] == ' '; int w = l - sp; uint32_t id = f->m[i] & 0x3FFFFu;
            if ((int)(f->m[i] >> 18) != w) id = (uint32_t)(strchr(SINGLE, f->t[i]) - SINGLE);
            at += jsc_put(o->b, at, id, sp); i += l;
        }
    } else return 0;
    put(o->b, at, 1, 0);
    return best - p;
}

/* ---------------- frames -> message ---------------- */
void js8_unpack(const js8_frame_t *f, js8_msg_t *m)
{
    memset(m, 0, sizeof *m); m->cmd = -1; m->num = JS8_NONUM;
    unsigned k = f->type & JS8_T_DATA ? 4u : (unsigned)get(f->b, 0, 3);
    if (k >= 4u) { m->kind = JS8_K_DATA; data_text(f, m->text); return; }
    if (k == 3u) {
        unsigned x = f->b[8];
        m->kind = JS8_K_DIR;
        uncall28((uint32_t)get(f->b, 3, 28), x >> 7, m->from); uncall28((uint32_t)get(f->b, 31, 28), x >> 6 & 1u, m->to);
        m->cmd = (int8_t)get(f->b, 59, 5); x &= 63u;
        if (x) m->num = (int8_t)((int)x - 31);
        return;
    }
    uncall50(get(f->b, 3, 50), k == 2u ? m->to : m->from);
    uint32_t v = (uint32_t)get(f->b, 53, 16), b3 = f->b[8] & 7u;
    if (k == 0u) { m->kind = v >> 15 ? JS8_K_CQ : JS8_K_HB; m->cq = (uint8_t)b3; ungrid15(v & 32767u, m->grid); return; }
    m->kind = k == 1u ? JS8_K_CALL : JS8_K_CDIR;
    if (v < NGRID) ungrid15(v, m->grid);
    else if (v >= NUSER && v < NMAXG) {
        v -= NUSER;
        if (v & 128u) { m->cmd = v & 64u ? JS8_C_HBSNR : JS8_C_SNR; if (v & 63u) m->num = (int8_t)((int)(v & 63u) - 31); }
        else m->cmd = (int8_t)(v & 31u);
    }
}

/* ---------------- text -> frames ---------------- */
int js8_clean(char *t)
{
    char *d = t, *s = t;
    while (*s == ' ') s++;
    for (; *s; s++) {
        char c = *s;
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        if (c < ' ' || c > '~') c = ' ';
        if (c == ' ' && (d == t || d[-1] == ' ')) continue;
        *d++ = c;
    }
    while (d > t && d[-1] == ' ') d--;
    *d = 0;
    return (int)(d - t);
}
static js8_frame_t *next(js8_build_t *b) { js8_frame_t *f = &b->f[b->n < JS8_MAXF ? b->n : JS8_MAXF - 1]; b->n++; memset(f, 0, sizeof *f); return f; }
static bool compound(js8_build_t *b, unsigned kind, const char *call, uint32_t num, unsigned b3)
{
    uint64_t c = call50(call);
    if (!c) return false;
    js8_frame_t *f = next(b);
    put(f->b, 0, 3, kind); put(f->b, 3, 50, c); put(f->b, 53, 16, num); put(f->b, 69, 3, b3);
    return true;
}
static const char *starts(const char *t, const char *w)        /* t = w + (end or space)? the rest */
{
    size_t n = strlen(w);
    if (strncmp(t, w, n)) return 0;
    return !t[n] || t[n] == ' ' || w[n - 1] == '?' || w[n - 1] == ':' ? t + n : 0;
}
bool js8_build_begin(js8_build_t *b, const char *my, const char *grid, const char *to, const char *text, int mode)
{
    memset(b, 0, sizeof *b); b->mode = (uint8_t)mode;
    int mk = call_kind(my);
    if (!mk || my[0] == '@' || !text[0]) return false;
    char call[13], line[JS8_TXMAX + 1]; const char *t = text;
    line[0] = 0; call[0] = 0;
    if (!to[0]) {
        int cq = -1;
        for (int i = 0; i < 8 && cq < 0; i++) if (starts(t, CQ[i])) { cq = i; t = starts(t, CQ[i]); }
        bool hb = false;
        if (cq < 0) { const char *r = starts(t, "HEARTBEAT"); if (!r) r = starts(t, "HB"); if (r) { hb = true; t = r; } }
        if (cq >= 0 || hb) {
            uint32_t g = NMAXG;
            if (t[0] == ' ' && strlen(t + 1) >= 4 && is_grid(t + 1) && (!t[5] || t[5] == ' ')) { g = grid15(t + 1); t += 5; }
            if (!compound(b, 0, my, g | (hb ? 0u : 32768u), hb ? 0u : (unsigned)cq)) return false;
        } else {                                               /* the text may start with a call of its own */
            int n = 0; while (t[n] && t[n] != ' ' && n < 12) n++;
            if (t[n] == ' ' && n < 12) { memcpy(call, t, (size_t)n); call[n] = 0; if (call_kind(call)) t += n + 1; else call[0] = 0; }
            if (!call[0]) { strcpy(line, my); strcat(line, ": "); }
        }
    } else { if (strlen(to) > 12) return false; strcpy(call, to); }
    if (call[0]) {
        int tk = call_kind(call), cmd = JS8_C_TEXT, num = JS8_NONUM; const char *r = t; unsigned x = 0;
        if (!tk || !strcmp(call, my)) return false;
        static const uint8_t ORD[] = { 30, 22, 19, 10, 0, 16, 4, 6, 12, 3, 7, 8, 13, 11, 24, 9, 2, 14, 28, 27, 26, 29, 25, 23, 21, 20, 18, 17, 15, 1, 5 };
        for (unsigned i = 0; i < sizeof ORD; i++) {
            const char *q = ORD[i] == 5 ? (t[0] == '>' ? t + 1 : 0) : starts(t, CMD[ORD[i]]);
            if (!q) continue;
            cmd = ORD[i]; r = q;
            if (cmd == JS8_C_QMSGS && *r == '?') r++;
            break;
        }
        if (cmd == JS8_C_SNR || cmd == JS8_C_HBSNR) {
            const char *q = r; int s = 1, v = 0, k = 0;
            if (*q == ' ') q++;
            if (*q == '+' || *q == '-') s = *q++ == '-' ? -1 : 1;
            while (k < 2 && dig(*q)) { v = v * 10 + *q++ - '0'; k++; }
            if (k && v <= 31) { v *= s; num = v < -30 ? -30 : v; r = q; }
        }
        if (num != JS8_NONUM) x = (unsigned)(num + 31);
        if (mk == 2 || tk == 2) {                              /* a long call needs its own frame */
            if (!compound(b, 1, my, grid15(grid), 0)) return false;
            uint32_t v = cmd == JS8_C_SNR ? 128u | x : cmd == JS8_C_HBSNR ? 192u | x : (uint32_t)cmd;
            if (!compound(b, 2, call, NUSER + v, 0)) return false;
        } else {
            bool pf = false, pt = false; uint32_t a = call28(my, &pf), c = call28(call, &pt);
            if (!a || !c) return false;
            js8_frame_t *f = next(b);
            put(f->b, 0, 3, 3); put(f->b, 3, 28, a); put(f->b, 31, 28, c); put(f->b, 59, 5, (uint64_t)cmd);
            f->b[8] = (uint8_t)((unsigned)pf << 7 | (unsigned)pt << 6 | x);
        }
        t = r;
        if (js8_cmd_checked(cmd) && *t) {
            while (*t == ' ') t++;
            size_t n = strlen(t);
            if (n + 5 > sizeof line) return false;
            memcpy(line, t, n + 1);
            if (n && !(!strcmp(call, "@APRSIS") && (cmd == JS8_C_MSG || cmd == JS8_C_MSGTO))) { char s[4]; sum3(line, (int)n, s); line[n] = ' '; strcpy(line + n + 1, s); }
            t = "";
        } else if (cmd == JS8_C_GRID) while (*t == ' ') t++;
    }
    size_t n = strlen(line);
    if (n + strlen(t) >= sizeof line) return false;
    strcat(line, t);
    if (line[0]) js8_find_begin(&b->find, line); else b->done = 1;
    if (b->done) { b->f[0].type |= JS8_T_FIRST; b->f[b->n - 1].type |= JS8_T_LAST; }
    return true;
}
bool js8_build_step(js8_build_t *b, int blocks)
{
    if (b->done) return true;
    if (!js8_find_step(&b->find, blocks)) return false;
    b->done = 1;
    for (int p = 0; p < b->find.n; ) {
        js8_frame_t f; int k = data_frame(&b->find, p, &f, b->mode);
        if (!k || b->n >= JS8_MAXF) { b->n = 0; return true; }
        *next(b) = f; p += k;
    }
    b->f[0].type |= JS8_T_FIRST; b->f[b->n - 1].type |= JS8_T_LAST;
    return true;
}
