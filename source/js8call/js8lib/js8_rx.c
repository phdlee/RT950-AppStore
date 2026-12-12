/* js8_rx.c - see js8_rx.h (GPL-3.0) */
#include "js8_rx.h"
#include "js8_trig.h"
#include <string.h>
#ifdef JS8_HOST
#include <math.h>
#define root sqrtf
#else
#include "cec_sdk.h"
#define log10f(x) mathf->log10f(x)
static inline float root(float x) { float r; __asm__("vsqrt.f32 %0, %1" : "=t"(r) : "t"(x)); return r; }      /* the SDK links no libm */
#endif

#define WARM (6 * JS8_OSR + 1)
#ifndef JS8_HW
#define JS8_HW 0.7f                                       /* weight of the coarse history */
#endif
#ifndef JS8_NA
#define JS8_NA 0.015f                                     /* noise tracking a half step */
#endif
#ifndef JS8_LQ
#define JS8_LQ 2.5f                                       /* soft bit steps per amplitude / noise */
#endif
#ifndef JS8_RF
#define JS8_RF 1
#define JS8_RG 18
#endif
#ifndef JS8_THR2
#define JS8_THR2 25                                       /* both sync blocks */
#endif
#define JS8_NFOC 8                                        /* followers kept for the partner */
#define S16 (1.0f / 32767.0f)
static inline float sin9600(uint32_t i)                 /* sin(2 pi i / 9600), i 0..9599 */
{
    float s = S16;
    if (i >= 4800u) { i -= 4800u; s = -S16; }
    if (i > 2400u) i = 4800u - i;
    int k = (int)(i >> 3), a = JS8_SIN[k];               /* every 8th value is in the table: a line between (error < 4e-6) */
    return ((float)a + (float)((JS8_SIN[k + 1] - a) * (int)(i & 7u)) * 0.125f) * s;
}
static inline float cos9600(uint32_t i) { i += 2400u; return sin9600(i >= 9600u ? i - 9600u : i); }

/* ---------------- complex FFT in place, decimation in frequency, radix 4 / 2 / 3 / 5; the output stays digit reversed ---------------- */
static const uint8_t RAD[JS8_NMODE][6] = { { 4, 4, 2, 3, 5, 0 }, { 4, 3, 5, 5, 0, 0 }, { 2, 3, 5, 5, 0, 0 } };   /* 480, 300, 150 */
static void fft(float *z, int N, const uint8_t *rad)
{
    int len = N;
    for (const uint8_t *rp = rad; *rp; rp++) {
        int R = *rp, m = len / R;
        uint32_t tw = 9600u / (uint32_t)len;
        for (int j = 0; j < m; j++) {
            float wr[5], wi[5];
            for (int k = 1; k < R; k++) { uint32_t a = (uint32_t)(j * k) * tw; wr[k] = cos9600(a); wi[k] = -sin9600(a); }
            for (int o = j; o < N; o += len) {
                float *p[5], ar[5], ai[5], br[5], bi[5];
                for (int k = 0; k < R; k++) { p[k] = z + 2 * (o + k * m); ar[k] = p[k][0]; ai[k] = p[k][1]; }
                if (R == 4) {
                    float s0 = ar[0] + ar[2], t0 = ai[0] + ai[2], s1 = ar[0] - ar[2], t1 = ai[0] - ai[2];
                    float s2 = ar[1] + ar[3], t2 = ai[1] + ai[3], s3 = ar[1] - ar[3], t3 = ai[1] - ai[3];
                    br[0] = s0 + s2; bi[0] = t0 + t2; br[2] = s0 - s2; bi[2] = t0 - t2;
                    br[1] = s1 + t3; bi[1] = t1 - s3; br[3] = s1 - t3; bi[3] = t1 + s3;
                } else if (R == 2) {
                    br[0] = ar[0] + ar[1]; bi[0] = ai[0] + ai[1]; br[1] = ar[0] - ar[1]; bi[1] = ai[0] - ai[1];
                } else if (R == 3) {
                    const float q = 0.8660254038f;
                    float sr = ar[1] + ar[2], si = ai[1] + ai[2], dr = (ar[1] - ar[2]) * q, di = (ai[1] - ai[2]) * q;
                    float cr = ar[0] - 0.5f * sr, ci = ai[0] - 0.5f * si;
                    br[0] = ar[0] + sr; bi[0] = ai[0] + si; br[1] = cr + di; bi[1] = ci - dr; br[2] = cr - di; bi[2] = ci + dr;
                } else {
                    const float c1 = 0.3090169944f, c2 = -0.8090169944f, s1 = 0.9510565163f, s2 = 0.5877852523f;
                    float a1 = ar[1] + ar[4], a2 = ar[2] + ar[3], b1 = ar[1] - ar[4], b2 = ar[2] - ar[3];
                    float e1 = ai[1] + ai[4], e2 = ai[2] + ai[3], f1 = ai[1] - ai[4], f2 = ai[2] - ai[3];
                    br[0] = ar[0] + a1 + a2; bi[0] = ai[0] + e1 + e2;
                    float r1 = ar[0] + c1 * a1 + c2 * a2, i1 = ai[0] + c1 * e1 + c2 * e2, r2 = ar[0] + c2 * a1 + c1 * a2, i2 = ai[0] + c2 * e1 + c1 * e2;
                    float u1 = s1 * f1 + s2 * f2, v1 = s1 * b1 + s2 * b2, u2 = s2 * f1 - s1 * f2, v2 = s2 * b1 - s1 * b2;
                    br[1] = r1 + u1; bi[1] = i1 - v1; br[4] = r1 - u1; bi[4] = i1 + v1;
                    br[2] = r2 + u2; bi[2] = i2 - v2; br[3] = r2 - u2; bi[3] = i2 + v2;
                }
                p[0][0] = br[0]; p[0][1] = bi[0];
                for (int k = 1; k < R; k++) { p[k][0] = br[k] * wr[k] - bi[k] * wi[k]; p[k][1] = br[k] * wi[k] + bi[k] * wr[k]; }
            }
        }
        len = m;
    }
}
static int pos(int k, int N, const uint8_t *rad)             /* where the output k is */
{
    int p = 0;
    for (int len = N; *rad; rad++) { len /= *rad; p += (k % *rad) * len; k /= *rad; }
    return p;
}

/* ---------------- the spectrum of the last symbol: the bins (half = 0) or the half bins between them (1), left in w.f ---------------- */
static void spectrum(js8rx_t *r, int half)
{
    int N = r->sym, M = N / 2;
    float *z = r->w.f;
    const int16_t *x = r->x; int p = r->xp;                  /* the oldest sample */
    #define X(i) ((float)x[(p + (i)) < N ? p + (i) : p + (i) - N])
    if (!half) for (int i = 0; i < M; i++) { z[2 * i] = X(2 * i); z[2 * i + 1] = X(2 * i + 1); }
    else {                                                   /* X(2k + 1/2) = FFT[(x[n] - j x[n + N/2]) e^(-j pi n / N)] */
        uint32_t tw = 4800u / (uint32_t)N;
        for (int i = 0; i < M; i++) {
            float a = X(i), b = -X(i + M), c = cos9600((uint32_t)i * tw), s = -sin9600((uint32_t)i * tw);
            z[2 * i] = a * c - b * s; z[2 * i + 1] = a * s + b * c;
        }
    }
    #undef X
    fft(z, M, RAD[r->mode]);
}
static float power(const js8rx_t *r, int half, int k)        /* of bin k (+ 1/2) after spectrum() */
{
    int N = r->sym, M = N / 2; const float *z = r->w.f; const uint8_t *rad = RAD[r->mode];
    if (half) {                                              /* even k = Z[k / 2], odd k = conj Z[M - (k + 1) / 2] */
        int q = pos(k & 1 ? M - (k + 1) / 2 : k / 2, M, rad);
        return z[2 * q] * z[2 * q] + z[2 * q + 1] * z[2 * q + 1];
    }
    int a = pos(k, M, rad), b = pos(M - k, M, rad);          /* a real FFT from the half length one */
    float zr = z[2 * a], zi = z[2 * a + 1], yr = z[2 * b], yi = -z[2 * b + 1];
    float er = 0.5f * (zr + yr), ei = 0.5f * (zi + yi), dr = 0.5f * (zi - yi), di = -0.5f * (zr - yr);
    uint32_t t = (uint32_t)k * (9600u / (uint32_t)N);
    float c = cos9600(t), s = -sin9600(t), re = er + dr * c - di * s, im = ei + dr * s + di * c;
    return re * re + im * im;
}

/* ---------------- channels ---------------- */
/* amplitude / noise -> 4 bits: linear for weak signals (steps of 0.4), 20 % steps above 3, so strong signals still show their shape */
static const float LV_A[16] = { 0.1f, 0.4f, 0.8f, 1.2f, 1.6f, 2.0f, 2.4f, 2.8f, 3.4f, 4.2f, 5.2f, 6.5f, 8.1f, 10.1f, 12.7f, 16.0f };
static const float LV_P[16] = { 0.0f, 0.04f, 0.36f, 1.0f, 1.96f, 3.24f, 4.84f, 6.76f, 9.61f, 14.4f, 22.1f, 34.2f, 53.3f, 82.8f, 130.0f, 206.0f };   /* power / noise: the lower edge */
static inline unsigned level(float p) { unsigned i = p >= LV_P[8] ? 8 : 0; if (p >= LV_P[i + 4]) i += 4; if (p >= LV_P[i + 2]) i += 2; return p >= LV_P[i + 1] ? i + 1 : i; }
static inline unsigned cell(const js8rx_t *r, int row, int b) { uint8_t v = r->ring[row][b >> 1]; return b & 1 ? v >> 4 : v & 15u; }

static void soft3(js8_ch_t *c, int d, const float a[8])       /* data symbol d 0..57: three soft bits from the tone amplitudes */
{
    float m0 = a[0] > a[1] ? a[0] : a[1], m1 = a[2] > a[3] ? a[2] : a[3], m2 = a[4] > a[5] ? a[4] : a[5], m3 = a[6] > a[7] ? a[6] : a[7];
    #define MX(x, y) ((x) > (y) ? (x) : (y))
    float l[3] = { MX(m2, m3) - MX(m0, m1), MX(m1, m3) - MX(m0, m2), MX(MX(a[1], a[3]), MX(a[5], a[7])) - MX(MX(a[0], a[2]), MX(a[4], a[6])) };
    #undef MX
    for (int i = 0; i < 3; i++) {                            /* 4 bits each: 8 + -7..7 */
        float v = l[i] * JS8_LQ + 8.5f; int q = v > 15.0f ? 15 : v < 1.0f ? 1 : (int)v, n = 3 * d + i;
        uint8_t *b = &c->llr[n >> 1]; *b = (uint8_t)(n & 1 ? (*b & 15) | q << 4 : (*b & 0xF0) | q);
    }
}

static float floor_of(const js8rx_t *r, int g)               /* a signal fills its own group: the quietest of it and its neighbours, not below half */
{
    int top = (r->nbin - 1) / JS8_GRP - 1; float v = r->noise[g], a = v;
    if (g > 0 && r->noise[g - 1] < a) a = r->noise[g - 1];
    if (g < top && r->noise[g + 1] < a) a = r->noise[g + 1];
    return a * 1.07f > v ? v : a * 1.07f < v * 0.25f ? v * 0.25f : a * 1.07f;
}
static void collect(js8rx_t *r, int half, int b0)
{
    for (int i = 0; i < JS8_NCH; i++) {
        js8_ch_t *c = &r->ch[i];
        if (c->st != 1 || (c->bin & 1) != half) continue;
        uint32_t dt = r->step - c->t0;
        if (dt % JS8_OSR) continue;
        int k = (int)(dt / JS8_OSR);
        if (k < 7) continue;
        int kb = b0 + (c->bin >> 1);
        float nf = floor_of(r, (c->bin + 7) / JS8_GRP);
        if (k >= 36 && k < 43) {                             /* the second sync block */
            int v = 0, cs = js8_costas(r->mode, 1)[k - 36];
            for (int t = 0; t < 8; t++) { int u = (int)level(power(r, half, kb + t) / nf); v += t == cs ? 7 * u : -u; }
            c->score2 = (int16_t)(c->score2 + v);
            if (k == 42) {
                int z = (int)c->score + c->score2 / 8;
                if (!c->focus && z < JS8_THR2) c->st = 0;    /* no sync there: a false start */
                c->score = (uint16_t)(z < 1 ? 1 : z);
            }
            continue;
        }
        float a[8], mx = 0.0f;
        for (int t = 0; t < 8; t++) { float q = power(r, half, kb + t) / nf; if (q > mx) mx = q; a[t] = root(q); }
        c->sig += mx * nf;
        soft3(c, k < 36 ? k - 7 : k - 14, a);
        if (k == 71) c->st = 2;
    }
}

static float band_noise(const js8rx_t *r)                     /* the median of the band: a strong signal lifts the groups around it */
{
    int n = r->nbin / JS8_GRP, k = 0; float lo = 0.0f;
    for (; k <= n / 2; k++) { float m = 1e30f; for (int i = 0; i < n; i++) if (r->noise[i] > lo && r->noise[i] < m) m = r->noise[i]; if (m > 1e29f) break; lo = m; }
    return lo > 1.0f ? lo : 1.0f;
}
static void from_history(js8rx_t *r, js8_ch_t *c)             /* the data symbols 0..28 (frame symbols 7..35) */
{
    uint32_t base = c->t0 / JS8_OSR; unsigned o = c->t0 % JS8_OSR;      /* rows hold the symbols that end at the steps n * OSR */
    float w1 = (float)o / JS8_OSR, w0 = 1.0f - w1;
    int b = c->bin >> 1, odd = c->bin & 1;
    for (int k = 7; k < 36; k++) {
        const uint8_t *q0 = r->hist[(base + (uint32_t)k) % JS8_HIST], *q1 = r->hist[(base + (uint32_t)k + 1u) % JS8_HIST];
        float a[8];
        for (int t = 0; t < 8; t++) {
            int i = b + t; float v = 0.0f;
            for (int h = 0; h <= odd; h++, i++) v += w0 * LV_A[i & 1 ? q0[i >> 1] >> 4 : q0[i >> 1] & 15] + w1 * LV_A[i & 1 ? q1[i >> 1] >> 4 : q1[i >> 1] & 15];
            a[t] = v * (odd ? 0.5f : 1.0f) * JS8_HW;
        }
        soft3(c, k - 7, a);
    }
}
static int sync_at(const js8rx_t *r, uint32_t step, int b, int blk)   /* the sync sum of a block that ends with that step: its tones against the other ones */
{
    const uint8_t *cs = js8_costas(r->mode, blk); int s = 0;
    for (int k = 0; k < 7; k++) {
        int row = (int)((step / JS8_RSTEP + JS8_ROWS - (uint32_t)(6 - k) * (JS8_OSR / JS8_RSTEP)) % JS8_ROWS);
        for (int t = 0; t < 8; t++) { int u = (int)cell(r, row, b + 2 * t); s += t == cs[k] ? 7 * u : -u; }
    }
    return s < 0 ? 0 : s >> 3;
}
static void found(js8rx_t *r, int b, unsigned s, uint8_t focus, int mid)
{
    uint32_t t0 = r->step - (6u + 36u * (unsigned)mid) * JS8_OSR;
    if (mid && r->hstart + 7u * JS8_OSR > r->step - 35u * JS8_OSR) return;
    int at = -1, nf = 0, wf = -1; unsigned worst = 0xFFFF;      /* nf, wf: the partner's followers, the weakest of them */
    for (int i = 0; i < JS8_NCH; i++) {
        js8_ch_t *c = &r->ch[i];
        if (c->st == 1 && c->focus) { nf++; if (wf < 0 || c->score < r->ch[wf].score) wf = i; }
        if (!c->st) { if (worst) { at = i; worst = 0; } continue; }
        if (c->st != 1) continue;
        int df = (int)c->bin - b; uint32_t dt = t0 - c->t0;
        if (df >= -2 && df <= 2 && (mid ? dt + 4u <= 8u && !c->mid : 0)) return;     /* already followed from its start */
        if (df >= -2 && df <= 2 && dt <= 3) {                /* the same frame: the better start */
            if (s <= c->score) return;
            at = i; worst = 0; nf = 0;
            break;
        }
        unsigned v = c->focus ? 0xFFFE : c->st == 2 ? 0xFFFE : c->score;
        if (c->st == 1 && !c->focus && r->step - c->t0 > 43u * JS8_OSR) v = c->score / 2u;
        if (v < worst) { worst = v; at = i; }
    }
    if (focus && nf >= JS8_NFOC) { at = wf; worst = r->ch[wf].score; }     /* the partner's signal looks like a start now and then: the others need their share */
    if (at < 0 || (worst && worst >= s && (!focus || nf >= JS8_NFOC))) return;
    js8_ch_t *c = &r->ch[at];
    memset(c, 0, sizeof *c);
    c->bin = (uint16_t)b; c->t0 = t0; c->score = (uint16_t)(mid ? 2u * s : s); c->focus = focus; c->st = 1; c->mid = (uint8_t)mid;
    c->side = (uint8_t)sync_at(r, r->step - JS8_RSTEP, b, mid);
    r->n_cand++;
}

static void refine(js8rx_t *r)                                /* the ring keeps every 2nd step only: the neighbours' sums tell the one between */
{
    for (int i = 0; i < JS8_NCH; i++) {
        js8_ch_t *c = &r->ch[i];
        if (!c->st || c->side == 0xFF || r->step != c->t0 + (c->mid ? 42u : 6u) * JS8_OSR + JS8_RSTEP) continue;
        int d = (int)sync_at(r, r->step, c->bin, c->mid) - (int)c->side;
        c->side = 0xFF;
        int m = d < 0 ? -d : d, go = d < 0 ? -1 : 1;
        js8_ch_t *tw = 0;                                     /* not clear: follow both starts */
        if (m >= JS8_RF && m < JS8_RG) for (int j = 0; j < JS8_NCH && !tw; j++) if (!r->ch[j].st) tw = &r->ch[j];
        if (tw) { *tw = *c; tw->t0 += (uint32_t)go; if (tw->mid) from_history(r, tw); }
        else if (m >= (JS8_RF + JS8_RG) / 2) c->t0 += (uint32_t)go;
        if (c->mid) from_history(r, c);
    }
}

static void search(js8rx_t *r, int blk)                       /* the sync block blk (0 / 1) ends with the last step */
{
    if (r->gated) {                                          /* near a slot start only */
        uint32_t now = js8rx_ms(r) - (blk ? 43u : 7u) * JS8_MODE[r->mode].sym_ms;
        int32_t sl = JS8_MODE[r->mode].slot_ms, d = ((int32_t)now - r->phase - (int32_t)JS8_MODE[r->mode].delay_ms) % sl;
        if (d < 0) d += sl;
        if (d > sl / 2) d -= sl;
        if (d < -1200 || d > 1800) return;
    }
    int row[7];
    const uint8_t *cs = js8_costas(r->mode, blk);
    for (int k = 0; k < 7; k++) row[k] = (int)((r->step / JS8_RSTEP + JS8_ROWS - (uint32_t)(6 - k) * (JS8_OSR / JS8_RSTEP)) % JS8_ROWS);
    unsigned p1 = 0, p2 = 0;                                 /* local maximum in frequency */
    int nb = r->nbin - 14, wn[2] = { 0, 0 };                 /* wn: the sum of all 8 tones of the 7 symbols, sliding */
    for (int h = 0; h < 2; h++) for (int k = 0; k < 7; k++) for (int t = 0; t < 7; t++) wn[h] += (int)cell(r, row[k], h + 2 * t);
    for (int b = 0; b <= nb; b++) {
        unsigned s = 0;
        if (b < nb) {
            int q = 0, in = 0, out = 0, *w = &wn[b & 1];
            for (int k = 0; k < 7; k++) { q += (int)cell(r, row[k], b + 2 * cs[k]); in += (int)cell(r, row[k], b + 14); out += (int)cell(r, row[k], b); }
            *w += in; q = 8 * q - *w; *w -= out;
            s = q < 0 ? 0 : (unsigned)q >> 3;
        }
        if (p1 >= p2 && p1 > s && b) {
            int fb = b - 1; uint8_t fo = r->focus_bin && fb + 4 >= r->focus_bin && fb <= r->focus_bin + 4;
            if (p1 >= r->thr || (fo && p1 + 4u >= r->thr)) found(r, fb, p1, fo, blk);
        }
        p2 = p1; p1 = s;
    }
}

/* ---------------- one step: a quarter symbol ---------------- */
static float quart(const float *p, int n)                    /* noise power from the lower quarter of n <= 8 bins: a signal there does not lift it */
{
    float v[8];
    for (int i = 0; i < n; i++) { float x = p[i]; int j = i - 1; while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; } v[j + 1] = x; }
    return n == 8 ? (v[1] + v[2]) * 1.424f : (v[n / 2 - 1] + v[n / 2]) * 0.66f;
}
static void one_step(js8rx_t *r)
{
    int b0 = JS8_FLO * r->sym / JS8_FS, nb = r->nbin;
    r->step++;
    bool keep = r->step % JS8_RSTEP == 0, hk = r->step % JS8_OSR == 0;
    uint8_t *q = r->ring[r->step / JS8_RSTEP % JS8_ROWS], *hq = r->hist[r->step / JS8_OSR % JS8_HIST];
    if (keep) memset(q, 0, sizeof r->ring[0]);
    if (hk) memset(hq, 0, sizeof r->hist[0]);
    for (int half = 0; half < 2; half++) {
        int n = (nb - half + 1) / 2;
        spectrum(r, half);
        for (int g = 0; g * 8 < n; g++) {                    /* 8 bins of this pass: 16 half bins, one noise value */
            float P[8]; int i0 = g * 8, m = n - i0 < 8 ? n - i0 : 8;
            for (int i = 0; i < m; i++) P[i] = power(r, half, b0 + i0 + i);
            if (m >= 4) {
                float v = quart(P, m & ~1) + 1.0f;
                float a = r->warm < WARM ? 0.2f : JS8_NA;
                r->noise[g] += (v - r->noise[g]) * (r->warm || half ? a : 1.0f);
            } else r->noise[g] = r->noise[g - 1];
            if (!keep) continue;
            float k = 1.0f / floor_of(r, g);
            for (int i = 0; i < m; i++) {
                unsigned u = level(P[i] * k); int b = 2 * (i0 + i) + half;
                q[b >> 1] |= (uint8_t)(b & 1 ? u << 4 : u);
                if (hk && !half) hq[(i0 + i) >> 1] |= (uint8_t)((i0 + i) & 1 ? u << 4 : u);
            }
        }
        if (r->warm >= WARM && !r->cold) collect(r, half, b0);
    }
    if (r->warm < WARM) { if (++r->warm == WARM) r->hstart = r->step; return; }
    if (r->cold) { r->cold--; return; }
    if (keep) { refine(r); search(r, 0); search(r, 1); }
}

/* ---------------- audio in ---------------- */
int js8rx_push(js8rx_t *r, const int16_t *in, int n)          /* 9600 -> 6000 Hz: 5 / 8, 16 taps a phase */
{
    int i = 0;
    while (i < n && r->fill < r->hop) {
        r->dlp = (uint8_t)((r->dlp + 1) & 15); r->dl[r->dlp] = in[i++];
        while (r->ph < 5 && r->fill < r->hop) {
            const int16_t *h = JS8_RS[r->ph]; int32_t a = 0; unsigned q = r->dlp;
            for (int k = 0; k < 16; k++) { a += h[k] * r->dl[q]; q = (q - 1u) & 15u; }
            a >>= 15;
            r->x[r->xp] = (int16_t)(a > 32767 ? 32767 : a < -32768 ? -32768 : a);
            if (++r->xp >= r->sym) r->xp = 0;
            r->fill++;
            r->ph = (uint8_t)(r->ph + 8);
        }
        if (r->ph >= 5) r->ph = (uint8_t)(r->ph - 5);
    }
    if (r->fill >= r->hop) { r->fill = 0; one_step(r); }
    return i;
}
void js8rx_skip(js8rx_t *r, int n)
{
    int16_t z[32]; memset(z, 0, sizeof z);
    while (n > 0) n -= js8rx_push(r, z, n > 32 ? 32 : n);
}

void js8rx_jump(js8rx_t *r, uint32_t n)
{
    r->step += n * 5u / 8u / r->hop; r->fill = 0;
    for (int i = 0; i < JS8_NCH; i++) if (r->ch[i].st == 1) r->ch[i].st = 0;
    r->hstart = r->step + JS8_OSR; r->cold = WARM + JS8_OSR;                 /* fill the sync ring first; the noise levels stay */
}

/* ---------------- decode ---------------- */
bool js8rx_decode(js8rx_t *r, js8_rx_frame_t *o, bool *got)
{
    *got = false;
    js8_ch_t *c = 0;
    for (int i = 0; i < JS8_NCH; i++) {                      /* the partner first, then by sync */
        js8_ch_t *k = &r->ch[i];
        if (k->st == 2 && (!c || k->focus > c->focus || (k->focus == c->focus && k->score > c->score))) c = k;
    }
    if (!c) return false;
    c->st = 0;
    r->n_try++;
    int8_t soft[174];
    for (int i = 0; i < 174; i++) soft[i] = (int8_t)(((i & 1 ? c->llr[i >> 1] >> 4 : c->llr[i >> 1] & 15) - 8) * 8);
    int e = js8_decode(soft, &o->f, r->w.work, c->focus ? 40 : 20);
    if (e < 0) return true;
    uint32_t h = 2166136261u;
    for (int i = 0; i < 9; i++) h = (h ^ o->f.b[i]) * 16777619u;
    h = (h ^ o->f.type) * 16777619u;
    for (int i = 0; i < 12; i++) if (r->seen_h[i] == h && c->t0 + 8u >= r->seen_t[i] && c->t0 <= r->seen_t[i] + 8u) return true;   /* the same frame again */
    r->seen_h[r->seen_p] = h; r->seen_t[r->seen_p] = c->t0; r->seen_p = (uint8_t)((r->seen_p + 1) % 12);
    o->hz = (uint16_t)js8rx_hz(r, c->bin);
    float nb = band_noise(r), nf = floor_of(r, (c->bin + 7) / JS8_GRP);
    float s = c->sig / ((c->mid ? 29.0f : 58.0f) * (nf < nb ? nf : nb)) - 1.0f;
    s = s > 8.0f ? s : s - 1.7f * (8.0f - s) / 8.0f;         /* the strongest of 8: 2.7 x the noise without a signal */
    float db = 10.0f * log10f(s * (float)JS8_FS / (float)r->sym / 2500.0f);
    o->snr = (int8_t)(db < -30.0f ? -30.0f : db > 40.0f ? 40.0f : db + 1.0f + 0.5f * (db < 0.0f ? -1.0f : 1.0f));
    o->nerr = (uint8_t)e;
    o->t0_ms = c->t0 * r->hop / 6u - JS8_MODE[r->mode].sym_ms;
    r->n_ok++;
    *got = true;
    return true;
}

/* ---------------- control ---------------- */
void js8rx_begin(js8rx_t *r, int mode)
{
    memset(r, 0, sizeof *r);
    r->mode = (uint8_t)mode;
    r->sym = (uint16_t)(JS8_MODE[mode].sym_ms * 6u); r->hop = (uint16_t)(r->sym / JS8_OSR);
    r->nbin = (uint16_t)((JS8_FHI - JS8_FLO) * 2 * r->sym / JS8_FS);
#ifndef JS8_THR
#define JS8_THR 15
#endif
    r->thr = JS8_THR;
}
int js8rx_hz(const js8rx_t *r, int bin) { return JS8_FLO + bin * JS8_FS / (2 * r->sym); }
void js8rx_focus(js8rx_t *r, int hz) { int b = hz ? (hz - JS8_FLO) * 2 * r->sym / JS8_FS : 0; r->focus_bin = (uint16_t)(b > 0 && b < r->nbin ? b : 0); }
void js8rx_gate(js8rx_t *r, bool on, int32_t phase) { r->gated = on; r->phase = phase; }
uint32_t js8rx_ms(const js8rx_t *r) { return (uint32_t)((uint64_t)r->step * r->hop / 6u); }
int js8rx_active(const js8rx_t *r) { int n = 0; for (int i = 0; i < JS8_NCH; i++) n += r->ch[i].st != 0; return n; }
void js8rx_row(const js8rx_t *r, uint8_t *out, int w, int lo, int hi)
{
    int row = (int)(r->step / JS8_RSTEP % JS8_ROWS);
    for (int x = 0; x < w; x++) {
        int a = (lo + (hi - lo) * x / w - JS8_FLO) * 2 * r->sym / JS8_FS, b = (lo + (hi - lo) * (x + 1) / w - JS8_FLO) * 2 * r->sym / JS8_FS;
        unsigned m = 0;
        for (; a <= b; a++) if (a >= 0 && a < r->nbin) { unsigned v = cell(r, row, a); if (v > m) m = v; }
        out[x] = (uint8_t)m;
    }
}
