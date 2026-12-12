/* js8_code.c - see js8_code.h (GPL-3.0) */
#include "js8_code.h"
#include "js8_tables.h"
#include <string.h>

const js8_mode_t JS8_MODE[JS8_NMODE] = { { 160, 15000, 500, 625 }, { 100, 10000, 200, 1000 }, { 50, 6000, 100, 2000 } };

static const uint8_t COSTAS[2][3][7] = {
    { { 4, 2, 5, 6, 1, 3, 0 }, { 4, 2, 5, 6, 1, 3, 0 }, { 4, 2, 5, 6, 1, 3, 0 } },     /* Normal */
    { { 0, 6, 2, 3, 5, 4, 1 }, { 1, 5, 0, 2, 3, 6, 4 }, { 2, 5, 0, 6, 4, 1, 3 } },     /* the others */
};
const uint8_t *js8_costas(int mode, int block) { return COSTAS[mode != JS8_NORMAL][block]; }

static uint16_t crc12(const uint8_t *m)                        /* 11 bytes, the CRC field zero: the remainder of the 88 bits */
{
    uint16_t r = 0;
    for (int i = 0; i < 88; i++) {
        r = (uint16_t)((r << 1) | ((m[i >> 3] >> (7 - (i & 7))) & 1u));
        if (r & 0x1000u) r ^= 0x1C06u;
    }
    return r ^ 42u;
}
static int parity8(uint8_t x) { x ^= (uint8_t)(x >> 4); return (0x6996 >> (x & 15)) & 1; }

void js8_encode(const js8_frame_t *f, int mode, uint8_t t[79])
{
    uint8_t m[11];
    memcpy(m, f->b, 9); m[9] = (uint8_t)(f->type << 5); m[10] = 0;
    uint16_t c = crc12(m);
    m[9] |= (uint8_t)(c >> 7); m[10] = (uint8_t)(c << 1);
    for (int b = 0; b < 3; b++) memcpy(t + 36 * b, js8_costas(mode, b), 7);
    for (int i = 0; i < 87; i++) {
        uint8_t x = 0;
        for (int j = 0; j < 11; j++) x ^= (uint8_t)(JS8_GEN[i][j] & m[j]);
        int p = parity8(x), d = (m[i >> 3] >> (7 - (i & 7))) & 1, k = i / 3;
        if (i % 3 == 0) { t[7 + k] = 0; t[43 + k] = 0; }
        t[7 + k] = (uint8_t)(t[7 + k] << 1 | p); t[43 + k] = (uint8_t)(t[43 + k] << 1 | d);
    }
}

/* layered normalized min-sum: the bit sums are updated after every check (half the iterations of the flooding schedule) */
int js8_decode(const int8_t *llr, js8_frame_t *out, float *work, int max_iter)
{
    float *r = work, *L = work + JS8_EDGES;
    uint32_t e2 = 0;
    for (int i = 0; i < 174; i++) e2 += (uint32_t)(llr[i] * llr[i]);
    if (!e2) return -1;
    for (int i = 0; i < JS8_EDGES; i++) r[i] = 0.0f;
    for (int i = 0; i < 174; i++) L[i] = (float)llr[i];
    for (int it = 0; it < max_iter; it++) {
        int e = 0, bad = 0;
        for (int c = 0; c < 87; c++) {
            int n = JS8_CHK_N[c], at = 0;
            const uint8_t *b = JS8_CHK_BIT + e;
            float q[7], m1 = 1e9f, m2 = 1e9f; unsigned s = 0, hard = 0;
            for (int j = 0; j < n; j++) {
                hard ^= L[b[j]] > 0.0f;
                float v = L[b[j]] - r[e + j]; q[j] = v;
                if (v < 0.0f) { v = -v; s ^= 1u; }
                if (v < m1) { m2 = m1; m1 = v; at = j; } else if (v < m2) m2 = v;
            }
            bad += (int)hard;
            if (n & 1) s ^= 1u;                                 /* > 0 is a 1: an even number of ones = an even number of q > 0 */
            for (int j = 0; j < n; j++) {
                float v = (j == at ? m2 : m1) * 0.8f;
                /* ones among the others: odd -> this bit is 1 */
                unsigned odd = s ^ (q[j] < 0.0f ? 1u : 0u) ^ 1u;
                r[e + j] = odd ? v : -v;
                L[b[j]] = q[j] + r[e + j];
            }
            e += n;
        }
        if (bad && it + 1 < max_iter) continue;
        e = 0; bad = 0;
        for (int c = 0; c < 87 && !bad; c++) { unsigned h = 0; for (int j = 0; j < JS8_CHK_N[c]; j++) h ^= L[JS8_CHK_BIT[e + j]] > 0.0f; e += JS8_CHK_N[c]; bad = (int)h; }
        if (bad) continue;
        uint8_t m[11]; memset(m, 0, sizeof m);
        int nerr = 0, ones = 0;
        for (int i = 0; i < 174; i++) { int h = L[i] > 0.0f; ones += h; if (llr[i] && h != (llr[i] > 0)) nerr++; }
        if (!ones) return -1;
        for (int i = 0; i < 87; i++) if (L[87 + i] > 0.0f) m[i >> 3] |= (uint8_t)(0x80u >> (i & 7));
        uint16_t rx = (uint16_t)((m[9] & 0x1Fu) << 7 | m[10] >> 1);
        out->type = (uint8_t)(m[9] >> 5);
        m[9] &= 0xE0u; m[10] = 0;
        if (crc12(m) != rx) return -1;
        memcpy(out->b, m, 9);
        return nerr;
    }
    return -1;
}
