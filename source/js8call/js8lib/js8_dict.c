/* js8_dict.c - see js8_dict.h */
#include "js8_dict.h"
#include "js8_dictab.h"
#include <string.h>

#define END 26u
#define ESC 27u
#define BUF 480                                /* the longest packed block + 8 */
#define HDR 16u                                /* "JSD2", words, supplement words, supplement offset */
static js8_rd_t rdf;
static bool have;
static uint32_t nsup, sup_at;
static uint8_t ix[3u * 33u]; static uint32_t ix_blk = 0xFFFFFFFFu;     /* 32 block starts: a list read in order reads its index rarely */

bool js8_dict_open(js8_rd_t rd)
{
    char h[HDR]; uint32_t n;
    rdf = rd; ix_blk = 0xFFFFFFFFu; have = rd && rd(0, h, HDR) && !memcmp(h, "JSD2", 4);
    memcpy(&n, h + 4, 4); memcpy(&nsup, h + 8, 4); memcpy(&sup_at, h + 12, 4);
    if (!have || n != JS8_DN || nsup > 4096u) { have = false; nsup = 0; }
    return have;
}

typedef struct { uint32_t code, rng; const uint8_t *p; } rc_t;
static void rc_norm(rc_t *c) { while (c->rng < 1u << 24) { c->rng <<= 8; c->code = c->code << 8 | *c->p++; } }
static int rc_word(rc_t *c, char *out)         /* the next word */
{
    unsigned a = END, b = END; int n = 0;
    for (;;) {
        const uint8_t *q = JS8_DM[JS8_DC[a] * 28u + b]; uint32_t tot = 0, cum = 0, w = 0; unsigned s = 0;
        for (int i = 0; i < 14; i++) tot += (uint32_t)JS8_DW[q[i] & 15] + JS8_DW[q[i] >> 4];
        if (!tot) return 0;
        uint32_t r = c->rng / tot, v = c->code / r;
        for (; s < 28; s++) { w = JS8_DW[s & 1 ? q[s >> 1] >> 4 : q[s >> 1] & 15]; if (v < cum + w) break; cum += w; }
        if (s > 27) return 0;
        c->code -= r * cum; c->rng = r * w; rc_norm(c);
        if (s == END) break;
        char ch = (char)('A' + s);
        if (s == ESC) { r = c->rng >> 7; v = c->code / r; c->code -= r * v; c->rng = r; rc_norm(c); ch = (char)v; }
        if (n < 31) out[n++] = ch;
        a = b; b = s;
    }
    out[n] = 0;
    return n;
}
static bool rc_open(rc_t *c, uint32_t blk, uint8_t *buf)       /* false: no packed words in this block */
{
    uint32_t nb = (JS8_DN + JS8_DBLK - 1u) / JS8_DBLK;
    if (blk >= nb) return false;
    if (blk < ix_blk || blk >= ix_blk + 32u) { uint32_t k = nb + 1u - blk < 33u ? nb + 1u - blk : 33u; if (!rdf(HDR + 3u * blk, ix, 3u * k)) { ix_blk = 0xFFFFFFFFu; return false; } ix_blk = blk; }
    const uint8_t *o = ix + 3u * (blk - ix_blk);
    uint32_t a = o[0] | (uint32_t)o[1] << 8 | (uint32_t)o[2] << 16, n = (o[3] | (uint32_t)o[4] << 8 | (uint32_t)o[5] << 16) - a;
    if (!n || n > BUF - 8 || !rdf(HDR + 3u * (nb + 1u) + a, buf, n + 8u)) return false;
    c->code = (uint32_t)buf[0] << 24 | (uint32_t)buf[1] << 16 | (uint32_t)buf[2] << 8 | buf[3];
    c->rng = 0xFFFFFFFFu; c->p = buf + 4;
    return true;
}
static int grid_word(uint32_t i, char *o)
{
    uint32_t k = i - JS8_G0, f = k / 100u;
    o[0] = JS8_GF[2 * f]; o[1] = JS8_GF[2 * f + 1]; o[2] = (char)('0' + k / 10u % 10u); o[3] = (char)('0' + k % 10u); o[4] = 0;
    return 4;
}
int js8_dict_word(uint32_t idx, char *out)
{
    out[0] = 0;
    if (idx >= JS8_G0 && idx < JS8_G1) return grid_word(idx, out);
    if (idx >= JS8_DN) {
        uint32_t at = 0, s[16];
        for (uint32_t i = 0; have && i < nsup; i++) {
            if (!(i & 15u) && !rdf(sup_at + 4u * i, s, 4u * (nsup - i < 16u ? nsup - i : 16u))) return 0;
            uint32_t k = s[i & 15u] & 0x3FFFFu, n = s[i & 15u] >> 18;
            if (k == idx) { if (n > 31u || !rdf(sup_at + 4u * nsup + at, out, n)) return 0; out[n] = 0; return (int)n; }
            if (k > idx) break;
            at += n;
        }
        return 0;
    }
    uint8_t buf[BUF]; rc_t c; int n = 0;
    if (!have || !rc_open(&c, idx / JS8_DBLK, buf)) return 0;
    for (uint32_t i = idx / JS8_DBLK * JS8_DBLK; i <= idx; i++) if (i < JS8_G0 || i >= JS8_G1) n = rc_word(&c, out);
    return n;
}

static void match(js8_find_t *f, uint32_t idx, const char *w, int n)
{
    for (const char *p = f->t; (p = strchr(p, w[0])) != 0; p++) {
        uint32_t *m = &f->m[p - f->t];
        if ((int)(*m >> 18) < n && !strncmp(p, w, (size_t)n)) *m = idx | (uint32_t)n << 18;
    }
}
void js8_find_begin(js8_find_t *f, const char *text)
{
    memset(f, 0, sizeof *f);
    strncpy(f->t, text, JS8_TXMAX); f->n = (uint8_t)strlen(f->t);
    char w[32];
    for (uint32_t i = 0; i + 3 < f->n; i++) for (uint32_t k = 0; JS8_GF[k]; k += 2)         /* grid squares */
        if (f->t[i] == JS8_GF[k] && f->t[i + 1] == JS8_GF[k + 1] && f->t[i + 2] >= '0' && f->t[i + 2] <= '9' && f->t[i + 3] >= '0' && f->t[i + 3] <= '9') {
            uint32_t g = JS8_G0 + k * 50u + (uint32_t)(f->t[i + 2] - '0') * 10u + (uint32_t)(f->t[i + 3] - '0');
            if (g < 10704u || g > 10735u) f->m[i] = g | 4u << 18;      /* these 32 numbers are other signs in JS8Call */
        }
    uint32_t at = 0, s[16];                                   /* the supplement: ham words beyond the first JS8_DN */
    for (uint32_t i = 0; have && i < nsup; i++) {
        if (!(i & 15u) && !rdf(sup_at + 4u * i, s, 4u * (nsup - i < 16u ? nsup - i : 16u))) return;
        uint32_t n = s[i & 15u] >> 18;
        if (n < 32u && rdf(sup_at + 4u * nsup + at, w, n)) { w[n] = 0; match(f, s[i & 15u] & 0x3FFFFu, w, (int)n); }
        at += n;
    }
}
bool js8_find_step(js8_find_t *f, int blocks)
{
    uint8_t buf[BUF]; char w[32]; rc_t c;
    for (; blocks > 0; blocks--) {
        uint32_t i = f->blk * JS8_DBLK;
        if (i >= JS8_DN) return true;
        if (have && rc_open(&c, f->blk, buf)) for (uint32_t e = i + JS8_DBLK < JS8_DN ? i + JS8_DBLK : JS8_DN; i < e; i++) {
            if (i >= JS8_G0 && i < JS8_G1) continue;
            int n = rc_word(&c, w);
            if (n && i != 72u) match(f, i, w, n);
        }
        f->blk++;
    }
    return f->blk * JS8_DBLK >= JS8_DN;
}
