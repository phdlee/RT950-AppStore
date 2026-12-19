/*
 * DV Scanner - DMR / D-STAR / YSF / P25 signalling on the BK4829 in the CEC Radio look (work9).
 *
 *   y   0..19  the Dock's status bar
 *   y  20..95  left: protocol, the frequency, S meter, colour code / slot, quality | right: the call now (who -> whom, alias,
 *              D-STAR via, the slow data message)
 *   y  97..153 the symbol scope: the last 128 symbols over the 4FSK levels (GMSK: 2)
 *   y 156..170 the views: HEARD (the stations, newest on top), LOG (every event), FREQ (the scan list), ANALYZE (work30: the
 *              decoder's analysis lines - header sync / CRC with the calls it read, late entry, superframes, slow data parts,
 *              GPS / D-PRS text, unknown blocks in hex; also in the Dock log as "dvscan: an ...")
 *   y 302..319 the key bar
 *
 * Everything heavy is the Dock's (module dv): 24 kHz discriminator audio, the symbol clock, the frame syncs, DMR (BPTC, RS,
 * embedded LC, talker alias, SMS), D-STAR (header Viterbi, slow data). The app tunes the receiver (RX_FM), lends ~14.5 KB and
 * shows the events. Scan: the FREQ list, 1.2 s on each, held while a protocol is heard and 3 s after.
 * Keys: digits = frequency (MHz, 6 digits: 438500 = 438.500), encoder / UP DOWN 12.5 kHz (FREQ view: pick), LEFT / RIGHT
 * 6.25 kHz, A/B next scan frequency, VM scan (work18 key rule), * view, # speaker on / off, MENU (FREQ view) store the frequency in the picked row,
 * EXIT cancel the entry / leave, SIDE_B leave.
 */
#include "cec_sdk.h"
#include "ambe/dv_ambe.h"
#include "assets.h"

#define K_BG     RGB565(4, 7, 12)
#define K_CARD   RGB565(12, 18, 28)
#define K_CARD2  RGB565(20, 30, 44)
#define K_LINE   RGB565(30, 42, 58)
#define K_SEG    RGB565(26, 34, 46)
#define K_TEXT   RGB565(232, 238, 245)
#define K_SUB    RGB565(140, 152, 170)
#define K_DIM    RGB565(80, 92, 110)
#define K_ACC    RGB565(60, 200, 255)
#define K_AMB    RGB565(255, 184, 48)
#define K_RED    RGB565(255, 72, 72)
#define K_GRN    RGB565(72, 220, 120)
#define K_VIO    RGB565(170, 120, 255)
#define K_SEL    RGB565(16, 60, 96)
#define K_ON     RGB565(10, 40, 26)

static cec_font_t fT, fU, fU15, fM, fMid;
/* drawing goes in bands of 16 rows (the canvas): everything outside the band now is skipped, not only clipped - every band
   painted the whole screen part (an app tick took 450 ms in the emulator and the Dock's audio ring ran over) */
static int s_by0, s_by1 = 320;
static int tx_(const cec_font_t *f, int y, int x, const char *s, uint16_t c)
{
    if (y >= s_by1 || y + 24 <= s_by0) return x + font->width(f, s);
    return font->text(f, y, x, s, c, CEC_BG_CANVAS);
}
static int tw_(const cec_font_t *f, const char *s) { return font->width(f, s); }
static int txr(const cec_font_t *f, int y, int xr, const char *s, uint16_t c) { return tx_(f, y, xr - tw_(f, s), s, c); }
static int txc(const cec_font_t *f, int y, int xc, const char *s, uint16_t c) { return tx_(f, y, xc - tw_(f, s) / 2, s, c); }
static void rrect(int x, int y, int w, int h, int r, uint16_t c)
{
    int i0 = s_by0 > y ? s_by0 - y : 0, i1 = s_by1 < y + h ? s_by1 - y : h;
    for (int i = i0; i < i1; i++) {
        int in = 0;
        if (i < r) { int d = r - i; in = r - (int)mathf->sqrtf((float)(r * r - (d - 1) * (d - 1))); }
        else if (i >= h - r) { int d = i - (h - r) + 1; in = r - (int)mathf->sqrtf((float)(r * r - (d - 1) * (d - 1))); }
        if (in < 0) in = 0;
        gfx->hline(y + i, x + in, w - 2 * in, c);
    }
}
static int pill(int x, int y, const char *s, uint16_t fg, uint16_t bg)
{
    int w = tw_(&fT, s) + 8;
    rrect(x, y, w, 12, 4, bg);
    tx_(&fT, y + 1, x + 4, s, fg);
    return x + w + 3;
}

/* ---------------- state ---------------- */
#define NP 8
typedef struct { uint32_t magic; uint32_t f10; uint8_t view, mon, scan, sel; uint32_t pre[NP]; } cfg_t;
#define CFG_MAGIC 0x31535644u           /* "DVS1" */
static cfg_t C;
enum { V_HEARD, V_LOG, V_FREQ, V_ANA, V_N };
static const char *const VIEW_S[V_N] = { "HEARD", "LOG", "FREQ", "ANALYZE" };
static const char *const PROTO_S[CEC_DV_N] = { "--", "DMR", "D-STAR", "YSF", "P25" };
static const uint16_t PROTO_C[CEC_DV_N] = { K_DIM, K_ACC, K_AMB, K_VIO, K_GRN };
static const uint32_t PRE0[NP] = { 43345000u, 43850000u, 14537500u, 44600625u, 43900000u, 14550000u, 0, 0 };

static uint8_t pool[18432] __attribute__((aligned(8)));  /* the Dock's DV decoder (10184 B, 2026-12-10) + its audio ring (8 KB) = 18376 */
static uint32_t s_dvd;                                  /* the launch arg (0x80000000 | f10 from DV Detect) */
static uint8_t s_vok;                                   /* the Dock hands the D-STAR voice frames (DV v2 voice()) */
enum { SPK_OFF, SPK_RAW, SPK_VOICE };                   /* C.mon: the speaker - off, the receiver as it is, the decoded D-STAR voice */
static void spk_apply(void) { if (!dv) return; dv->set(CEC_DVP_MONITOR, C.mon == SPK_RAW); if (s_vok) dv->set(CEC_DVP_VOICE, C.mon == SPK_VOICE); }
/* 2026-12-10: the D-STAR voice (AMBE) is decoded here, not in the Dock (licence: ambe/dv_ambe.c, mbelib ISC). Each call's frames
   are captured while it is on the air (the receiver's data noise stays muted) and played after it ends */
static uint32_t s_ambe[DVA_BYTES / 4];                  /* dv_ambe.c's state */
static uint8_t s_vrec[16 * 10];                         /* voice() records */
static uint8_t s_vplay;                                 /* the DAC plays the call */
static int ambe_fill(uint16_t *dst, int n) { return dva_fill(s_ambe, dst, n); }   /* interrupt */
static void voice_stop(void)
{
    if (s_vplay) { audio->out_stop(); audio->speaker(false); s_vplay = 0; }
    dva_play_done(s_ambe);
}
static void voice_task(void)
{
    int n = dv->voice(s_vrec, 16);
    for (int k = 0; k < n; k++) {
        const uint8_t *r = s_vrec + k * 10;
        if (r[0] & CEC_DVVF_END) {
            dk_log("dvscan: voice capture %lu fr", (unsigned long)dva_cap_count(s_ambe));
            if (s_vplay) voice_stop();
            dva_play_arm(s_ambe);
            continue;
        }
        if (r[0] & CEC_DVVF_START) { if (s_vplay) voice_stop(); dva_cap_begin(s_ambe); }
        for (int i = 0; i < 72; i++) dva_bit(s_ambe, i, (r[1 + (i >> 3)] >> (i & 7)) & 1);
        dva_frame(s_ambe);
    }
    if (dva_play_pending(s_ambe)) dva_play_pump(s_ambe);       /* 2 frames a tick at most: the Dock decodes in the same loop */
    if (!s_vplay && dva_play_pending(s_ambe) && dva_ready(s_ambe)) {
        audio->out_start(8000, ambe_fill); audio->speaker(true); s_vplay = 1;
        dk_log("dvscan: voice play %lu fr", (unsigned long)dva_cap_count(s_ambe));
    } else if (s_vplay && !dva_play_pending(s_ambe)) {
        uint32_t fr = 0, er = 0; dva_stats(s_ambe, &fr, &er);
        voice_stop();
        dk_log("dvscan: voice play done (%lu fr, fixed %lu)", (unsigned long)fr, (unsigned long)er);
    }
}
static cec_dv_state_t st;
static int8_t sc[128];
static int dvret = -9;
static uint16_t rssi;
static uint32_t t_st, t_sc, t_rs, t_ev, t_scan, t_act, t_sec, t0, t_view;
static cec_fentry_t FE;                             /* work20: the common frequency entry (digits, * MHz done, # / MENU set) */
#define nent cec_fe_active(&FE)
static uint32_t st_sig;
enum { D_TOP = 1, D_VIEW = 2, D_SCOPE = 4 };
static uint8_t dirty;

typedef struct { uint8_t proto, on, slot, cc, grp, pad[3]; uint32_t src, dst, t0, t1; char who[14], to[14], extra[24]; } heard_t;
#define NH 6
static heard_t H[NH]; static uint8_t nh;
#define NL 11
static char L[NL][44]; static uint8_t nl;           /* the log: newest last */
static uint32_t nev;
#define NA 40
#define NAV 11                                      /* lines on the screen */
typedef struct { char s[40]; uint16_t c; } ana_t;
static ana_t A[NA]; static uint8_t na, aoff;        /* work30: the analysis lines, newest last; UP / DOWN scroll back (0 = the newest) */

static void save_cfg(void) { dk->data_write(0, &C, sizeof C); }
static void fmt_f(char *b, int n, uint32_t f) { dk_sprintf(b, n, "%lu.%05lu", (unsigned long)(f / 100000u), (unsigned long)(f % 100000u)); }
static void tune(void)
{
    radio->rx_tune(C.f10, RX_FM);
    t_scan = dk->millis();
    dk_log("dvscan: tune %lu", (unsigned long)C.f10);
}

/* ---------------- events -> heard list / log ---------------- */
static void dmr_to(char *b, int n, uint32_t dst, bool grp) { dk_sprintf(b, n, grp ? "TG %lu" : "ID %lu", (unsigned long)dst); }
static heard_t *find(uint8_t proto, uint32_t src, const char *who)
{
    for (int i = 0; i < nh; i++) {
        if (H[i].proto != proto) continue;
        if (proto == CEC_DV_DMR ? H[i].src == src : proto == CEC_DV_DSTAR ? !strcmp(H[i].who, who) : 1) return &H[i];
    }
    return 0;
}
static heard_t *top(uint8_t proto, uint32_t src, const char *who)       /* the station's row, moved to the top (new if needed) */
{
    heard_t *h = find(proto, src, who), t;
    if (h) t = *h; else { memset(&t, 0, sizeof t); t.proto = proto; t.src = src; t.t0 = dk->millis(); }
    int i = h ? (int)(h - H) : (nh < NH ? nh++ : NH - 1);
    for (; i > 0; i--) H[i] = H[i - 1];
    H[0] = t;
    return &H[0];
}
static void logl(const char *s)
{
    if (nl == NL) { for (int i = 1; i < NL; i++) memcpy(L[i - 1], L[i], sizeof L[0]); nl--; }
    uint32_t s10 = (dk->millis() - t0) / 1000u;
    dk_sprintf(L[nl++], sizeof L[0], "%02lu:%02lu %s", (unsigned long)(s10 / 60u % 100u), (unsigned long)(s10 % 60u), s);
}
static void ana(const char *s, uint16_t c)
{
    if (na == NA) { for (int i = 1; i < NA; i++) A[i - 1] = A[i]; na--; }
    uint32_t s10 = (dk->millis() - t0) / 100u;
    dk_sprintf(A[na].s, sizeof A[0].s, "%3lu.%lu %s", (unsigned long)(s10 / 10u % 1000u), (unsigned long)(s10 % 10u), s);
    A[na++].c = c;
    if (aoff && aoff < NA - NAV) aoff++;                  /* scrolled back: the same lines stay on the screen */
}
static void on_log(const cec_dv_ev_t *e)                 /* work30: an analysis line (and the calls a header gave, good or not) */
{
    const char *t = e->text;
    uint16_t c = !strncmp(t, "HDR ok", 6) || !strncmp(t, "SLOW HDR", 8) ? K_GRN : !strncmp(t, "HDR BAD", 7) ? K_RED
               : !strncmp(t, "MSG", 3) ? K_AMB : !strncmp(t, "GPS", 3) ? K_VIO : !strncmp(t, "SF", 2) ? K_DIM
               : !strncmp(t, "late", 4) || !strncmp(t, "HDR sync", 8) ? K_ACC : K_SUB;
    ana(t, c);
    if (e->from[0] || e->to[0]) {
        char b[40]; dk_sprintf(b, sizeof b, "  %s > %s  %s %s", e->from[0] ? e->from : "-", e->to[0] ? e->to : "-", e->via1, e->via2);
        ana(b, c == K_RED ? K_SUB : K_TEXT);
        dk_log("dvscan: an %s | %s > %s via %s %s", t, e->from, e->to, e->via1, e->via2);
    } else dk_log("dvscan: an %s", t);
}
static void on_ev(const cec_dv_ev_t *e)
{
    char b[48], to[16];
    heard_t *h;
    uint32_t now = dk->millis();
    if (e->kind == CEC_DVK_LOG) { on_log(e); return; }
    nev++;
    if (e->kind == CEC_DVK_SYNC && (e->flags & CEC_DVF_DETECT) && (e->proto == CEC_DV_DMR || e->proto == CEC_DV_DSTAR)) {
        /* work29: recognised by its repeating syncs only (this radio's audio cannot be decoded): one row per protocol */
        const char *nm = PROTO_S[e->proto];
        h = e->proto == CEC_DV_DMR ? top(CEC_DV_DMR, 0, 0) : top(CEC_DV_DSTAR, 0, nm);
        strcpy(h->who, nm); strcpy(h->to, "detected"); strcpy(h->extra, "signal seen, not decoded");
        h->on = 1; h->t1 = now; if (!h->t0) h->t0 = now;
        dk_sprintf(b, sizeof b, "%s detected (sync)", nm); logl(b);
        dk_log("dvscan: detect %s", nm);
        return;
    }
    switch (e->proto) {
    case CEC_DV_DMR:
        dmr_to(to, sizeof to, e->dst, (e->flags & CEC_DVF_GROUP) != 0);
        switch (e->kind) {
        case CEC_DVK_CALL:
            h = top(CEC_DV_DMR, e->src, 0);
            if (!h->who[0] || !h->extra[0]) dk_sprintf(h->who, sizeof h->who, "%lu", (unsigned long)e->src);
            strcpy(h->to, to); h->on = 1; h->slot = e->slot; h->cc = e->cc; h->grp = (e->flags & CEC_DVF_GROUP) != 0; h->dst = e->dst; h->t0 = h->t1 = now;
            dk_sprintf(b, sizeof b, "DMR %lu > %s%s", (unsigned long)e->src, to, (e->flags & CEC_DVF_LATE) ? " (late)" : ""); logl(b);
            break;
        case CEC_DVK_ALIAS:
            h = top(CEC_DV_DMR, e->src, 0);
            dk_sprintf(h->who, sizeof h->who, "%.13s", e->text); dk_sprintf(h->extra, sizeof h->extra, "ID %lu", (unsigned long)e->src); h->t1 = now;
            dk_sprintf(b, sizeof b, "DMR alias %lu = %s", (unsigned long)e->src, e->text); logl(b);
            break;
        case CEC_DVK_END:
            if ((h = find(CEC_DV_DMR, e->src, 0)) != 0) { h->on = 0; h->t1 = now; }
            dk_sprintf(b, sizeof b, "DMR end %lu > %s", (unsigned long)e->src, to); logl(b);
            break;
        case CEC_DVK_DATA:
            dk_sprintf(b, sizeof b, "DMR data %lu > %s %s", (unsigned long)e->src, to, e->text); logl(b);
            break;
        case CEC_DVK_TEXT:
            h = top(CEC_DV_DMR, e->src, 0);
            if (!h->who[0]) dk_sprintf(h->who, sizeof h->who, "%lu", (unsigned long)e->src);
            strcpy(h->to, to); dk_sprintf(h->extra, sizeof h->extra, "SMS %.19s", e->text); h->t1 = now;
            dk_sprintf(b, sizeof b, "SMS %lu: %.24s", (unsigned long)e->src, e->text); logl(b);
            break;
        case CEC_DVK_CSBK:
            dk_sprintf(b, sizeof b, "CSBK %02X %lu > %lu", e->op, (unsigned long)e->src, (unsigned long)e->dst); logl(b);
            break;
        default: break;
        }
        break;
    case CEC_DV_DSTAR:
        if (e->kind == CEC_DVK_CALL) {
            h = top(CEC_DV_DSTAR, 0, e->from);
            dk_sprintf(h->who, sizeof h->who, "%.13s", e->from); dk_sprintf(h->to, sizeof h->to, "%.9s", e->to[0] ? e->to : "?");
            dk_sprintf(h->extra, sizeof h->extra, e->via1[0] ? "via %.8s" : "", e->via1); h->on = 1; h->t0 = h->t1 = now;
            dk_sprintf(b, sizeof b, "D-STAR %s > %s %s", e->from, e->to, e->via1); logl(b);
        } else if (e->kind == CEC_DVK_TEXT) {
            h = top(CEC_DV_DSTAR, 0, e->from);
            if (!h->who[0]) dk_sprintf(h->who, sizeof h->who, "%.13s", e->from);
            dk_sprintf(h->extra, sizeof h->extra, "\"%.20s\"", e->text); h->t1 = now;
            dk_sprintf(b, sizeof b, "D-STAR msg: %s", e->text); logl(b);
        } else if (e->kind == CEC_DVK_END) {
            if ((h = find(CEC_DV_DSTAR, 0, e->from)) != 0) { h->on = 0; h->t1 = now; }
            dk_sprintf(b, sizeof b, "D-STAR end %s", e->from); logl(b);
        }
        break;
    case CEC_DV_YSF: case CEC_DV_P25:
        h = top(e->proto, 0, 0);
        if (e->proto == CEC_DV_YSF) { strcpy(h->who, "C4FM"); strcpy(h->to, "System Fusion"); }
        else { dk_sprintf(h->who, sizeof h->who, "NAC %03X", e->nac); strcpy(h->to, "P25 Phase 1"); }
        h->on = 1; h->t1 = now; if (!h->t0) h->t0 = now;
        dk_sprintf(b, sizeof b, "%s %s", PROTO_S[e->proto], h->who); logl(b);
        break;
    default: break;
    }
    dk_log("dvscan: ev %s %u text '%s' src %lu dst %lu from '%s' to '%s'", PROTO_S[e->proto % CEC_DV_N], e->kind, e->text, (unsigned long)e->src, (unsigned long)e->dst, e->from, e->to);
}

/* ---------------- drawing ---------------- */
#define BAND 16
static void draw_band(int y0, int y1, void (*p)(int, int))
{
    for (int y = y0; y < y1; y += BAND) { int e = y + BAND < y1 ? y + BAND : y1; gfx->canvas_open(0, 240, y, e, K_BG); s_by0 = y; s_by1 = e; p(y, e); gfx->canvas_flush(); }
    s_by0 = 0; s_by1 = 320;
}
static void p_left(void)
{
    uint8_t pr = st.proto < CEC_DV_N ? st.proto : 0;
    rrect(2, 22, 118, 73, 6, K_CARD);
    int x = pill(6, 25, "DV", K_BG, pr ? PROTO_C[pr] : K_SUB);
    x = pill(x, 25, pr ? PROTO_S[pr] : "IDLE", pr ? PROTO_C[pr] : K_DIM, K_CARD2);
    if (C.scan) pill(x, 25, "SCAN", K_BG, K_AMB);
    char b[20];
    if (nent) {                                                    /* typing */
        cec_fe_text(&FE, b, sizeof b);
        tx_(&fMid, 40, 7, b, K_AMB);
    } else {
        uint32_t f = C.f10;
        dk_sprintf(b, sizeof b, "%lu.%03lu", (unsigned long)(f / 100000u), (unsigned long)(f / 100u % 1000u));
        int e = tx_(&fMid, 40, 7, b, K_TEXT);
        if (f % 100u) { dk_sprintf(b, sizeof b, "%02lu", (unsigned long)(f % 100u)); tx_(&fM, 51, e + 1, b, K_SUB); }
    }
    tx_(&fT, 41, 100, "MHz", K_DIM);
    int dbm = (int)(rssi / 2u) - 160, su = dbm < -121 ? 0 : (dbm + 127) / 6;
    if (su > 12) su = 12;
    for (int i = 0; i < 12; i++) gfx->fill(67, 7 + i * 7, 5, 6, i < su ? (i < 9 ? K_GRN : i < 11 ? K_AMB : K_RED) : K_SEG);
    dk_sprintf(b, sizeof b, su <= 9 ? "S%d" : "S9+%d", su <= 9 ? su : (su - 9) * 6); txr(&fT, 65, 116, b, K_TEXT);
    dk_sprintf(b, sizeof b, "%d dBm", dbm); tx_(&fT, 76, 7, b, K_SUB);
    if (pr == CEC_DV_DMR) { dk_sprintf(b, sizeof b, "CC %u", st.cc); txr(&fT, 76, 116, b, K_ACC); }
    else if (st.inv) txr(&fT, 76, 116, "INV", K_SUB);
    /* quality */
    tx_(&fT, 85, 7, "Q", K_DIM);
    rrect(16, 88, 62, 5, 2, K_SEG);
    if (st.sig) rrect(16, 88, 2 + st.sig * 60 / 100, 5, 2, st.sig > 75 ? K_GRN : st.sig > 50 ? K_AMB : K_RED);
    dk_sprintf(b, sizeof b, "%lu fr", (unsigned long)st.frames); txr(&fT, 85, 116, b, K_DIM);
}
static void p_right(void)
{
    bool on = st.active != 0;
    rrect(122, 22, 116, 73, 6, on ? K_ON : K_CARD);
    char b[40];
    if (dvret) {
        rrect(122, 22, 116, 73, 6, RGB565(60, 14, 18));
        tx_(&fU, 26, 127, "NO DV DECODER", K_RED);
        if (dvret == -7) { tx_(&fT, 42, 127, "the firmware has no DV", K_TEXT); tx_(&fT, 53, 127, "module: update the Dock", K_TEXT); tx_(&fT, 64, 127, "(CECRT950ProBase.zip", K_SUB); tx_(&fT, 75, 127, " of 2026-11-29 or newer)", K_SUB); }
        else if (dvret == -3) { tx_(&fT, 42, 127, "another decoder runs", K_TEXT); tx_(&fT, 53, 127, "(FT8 / CW / RTTY ...)", K_SUB); tx_(&fT, 64, 127, "close that app first", K_SUB); }
        else { char b[24]; dk_sprintf(b, sizeof b, "start error %d", dvret); tx_(&fT, 42, 127, b, K_TEXT); }
        return;
    }
    int sl = (st.active & 2) && !(st.active & 1) ? 1 : 0;
    if (st.active & 3) {                                           /* a DMR call */
        dk_sprintf(b, sizeof b, "DMR  %s%u  CC %u", sl ? "TS" : st.src[1] ? "TS" : "", sl ? 2 : st.src[1] ? 1 : 0, st.cc);
        if (!st.src[1] && !sl) dk_sprintf(b, sizeof b, "DMR  CC %u", st.cc);
        tx_(&fT, 25, 127, b, K_ACC);
        if (st.alias[sl][0]) {
            tx_(&fU15, 35, 127, st.alias[sl], K_TEXT);
            dk_sprintf(b, sizeof b, "ID %lu", (unsigned long)st.src[sl]); tx_(&fT, 52, 127, b, K_SUB);
        } else { dk_sprintf(b, sizeof b, "%lu", (unsigned long)st.src[sl]); tx_(&fU15, 35, 127, b, K_TEXT); tx_(&fT, 52, 127, "radio ID", K_DIM); }
        tx_(&fT, 64, 127, ">", K_DIM);
        dmr_to(b, sizeof b, st.dst[sl], st.group[sl] != 0); tx_(&fU, 62, 136, b, K_AMB);
        tx_(&fT, 80, 127, st.group[sl] ? "group call" : "private call", K_SUB);
        if ((st.active & 3) == 3) txr(&fT, 80, 234, "2 slots", K_ACC);
        return;
    }
    if (st.active & 4) {                                           /* a D-STAR call */
        tx_(&fT, 25, 127, "D-STAR", K_AMB);
        tx_(&fU15, 35, 127, st.my, K_TEXT);
        tx_(&fT, 64, 127, ">", K_DIM); tx_(&fU, 62, 136, st.ur[0] ? st.ur : "?", K_AMB);
        if (nh && H[0].proto == CEC_DV_DSTAR) tx_(&fT, 80, 127, H[0].extra, K_SUB);
        return;
    }
    if (st.proto == CEC_DV_YSF || st.proto == CEC_DV_P25) {
        tx_(&fT, 25, 127, st.proto == CEC_DV_YSF ? "SYSTEM FUSION" : "P25 PHASE 1", PROTO_C[st.proto]);
        tx_(&fU15, 35, 127, nh && H[0].proto == st.proto ? H[0].who : PROTO_S[st.proto], K_TEXT);
        tx_(&fT, 56, 127, "frame sync heard", K_SUB);
        tx_(&fT, 68, 127, "no call data in v1", K_DIM);
        return;
    }
    tx_(&fT, 25, 127, "LISTENING", K_DIM);
    tx_(&fU, 38, 127, "DMR  D-STAR", K_SUB);
    tx_(&fU, 52, 127, "YSF  P25", K_SUB);
    tx_(&fT, 70, 127, C.scan ? "scanning the FREQ list" : "no digital signal", K_DIM);
    dk_sprintf(b, sizeof b, "%lu events", (unsigned long)nev); tx_(&fT, 81, 127, b, K_DIM);
}
static void p_top(int y0, int y1) { (void)y0; (void)y1; p_left(); p_right(); }
static void draw_top(void) { draw_band(20, 96, p_top); }
/* the symbol scope: 128 symbols, x = time, y = value; the 4 levels (GMSK 2) as lines */
#define SC_Y 98
#define SC_H 54
static void p_scope(int y0, int y1)
{
    rrect(2, SC_Y, 236, SC_H, 5, K_CARD);
    int mid = SC_Y + SC_H / 2;
    bool gm = st.proto == CEC_DV_DSTAR;
    static const int8_t LV4[4] = { 96, 32, -32, -96 };
    for (int i = 0; i < (gm ? 2 : 4); i++) {
        int v = gm ? (i ? -96 : 96) : LV4[i], y = mid - v * (SC_H / 2 - 4) / 112;
        if (y >= y0 && y < y1) for (int x = 40; x < 234; x += 6) gfx->hline(y, x, 3, K_LINE);
    }
    uint16_t c = st.proto ? PROTO_C[st.proto] : K_DIM;
    for (int i = 0; i < 128; i++) {
        int v = sc[i], y = mid - v * (SC_H / 2 - 4) / 112, x = 40 + i * 194 / 128;
        if (y < SC_Y + 2) y = SC_Y + 2;
        if (y > SC_Y + SC_H - 4) y = SC_Y + SC_H - 4;
        if (y + 2 <= y0 || y >= y1) continue;
        gfx->fill(y, x, 2, 2, i >= 112 ? K_TEXT : c);
    }
    tx_(&fT, mid - 11, 7, gm ? "GMSK" : "4FSK", st.proto ? PROTO_C[st.proto] : K_DIM);
    tx_(&fT, mid + 1, 7, "SYM", K_DIM);
}
static void draw_scope(void) { draw_band(96, 154, p_scope); }
static void p_tabs(int y0, int y1)
{
    (void)y0; (void)y1;
    int x = 4;
    for (int i = 0; i < V_N; i++) {
        bool a = C.view == i;
        int e = tx_(&fT, 157, x, VIEW_S[i], a ? K_ACC : K_DIM);
        if (a) gfx->fill(168, x, e - x, 2, K_ACC);
        x = e + 12;
    }
    char b[24];
    const char *spk = C.mon == SPK_VOICE ? (s_vplay ? "PLAY" : "VOICE") : C.mon == SPK_RAW ? "SPK RAW" : "SPK OFF";
    dk_sprintf(b, sizeof b, "%s  %lu ev", spk, (unsigned long)nev);
    txr(&fT, 157, 236, b, C.mon == SPK_VOICE ? K_GRN : C.mon ? K_AMB : K_SUB);
}
static void ago(char *b, int n, uint32_t ms) { uint32_t s = ms / 1000u; if (s < 60) dk_sprintf(b, n, "%lus", (unsigned long)s); else if (s < 3600) dk_sprintf(b, n, "%lum", (unsigned long)(s / 60u)); else dk_sprintf(b, n, "%luh", (unsigned long)(s / 3600u)); }
#define LY 172
static void p_heard(int y0, int y1)
{
    if (!nh) {
        txc(&fU, 214, 120, "no stations heard yet", K_SUB);
        txc(&fT, 232, 120, "tune a DMR / D-STAR frequency or press # to scan", K_DIM);
        return;
    }
    uint32_t now = dk->millis();
    for (int i = 0; i < nh; i++) {
        const heard_t *h = &H[i];
        int y = LY + i * 21;
        if (y >= y1 || y + 21 <= y0) continue;
        uint16_t pc = PROTO_C[h->proto % CEC_DV_N];
        if (h->on) rrect(2, y, 236, 20, 4, K_ON);
        gfx->fill(y + 2, 3, 3, 16, pc);
        int e = tx_(&fU, y + 1, 9, h->who, K_TEXT);
        e = tx_(&fT, y + 2, e + 5, ">", K_DIM);
        tx_(&fU, y + 1, e + 4, h->to, h->on ? K_AMB : K_SUB);
        char b[32], a[8];
        ago(a, sizeof a, now - h->t1);
        txr(&fT, y + 2, 235, h->on ? "ON AIR" : a, h->on ? K_GRN : K_DIM);
        if (h->proto == CEC_DV_DMR) dk_sprintf(b, sizeof b, h->slot ? "DMR TS%u CC%u" : "DMR CC%u", h->slot ? h->slot : h->cc, h->cc);
        else dk_sprintf(b, sizeof b, "%s", PROTO_S[h->proto % CEC_DV_N]);
        e = tx_(&fT, y + 12, 9, b, pc);
        tx_(&fT, y + 12, e + 6, h->extra, K_SUB);
    }
}
static void p_log(int y0, int y1)
{
    if (!nl) { txc(&fT, 220, 120, "the events appear here (calls, aliases, messages, data, CSBK)", K_DIM); return; }
    for (int i = 0; i < nl; i++) { int y = LY + i * 11 + 1; if (y < y1 && y + 11 > y0) tx_(&fM, y, 4, L[i], i == nl - 1 ? K_TEXT : K_SUB); }
}
static void p_ana(int y0, int y1)
{
    if (!na) {
        txc(&fU, 205, 120, "analysis log", K_SUB);
        txc(&fT, 224, 120, "D-STAR: header sync / CRC, calls, late entry,", K_DIM);
        txc(&fT, 236, 120, "superframes, message parts, GPS text, raw blocks", K_DIM);
        txc(&fT, 256, 120, "UP / DOWN: scroll   MENU: clear", K_DIM);
        return;
    }
    int first = na > NAV ? na - NAV - aoff : 0;
    if (first < 0) first = 0;
    for (int i = 0; i < NAV && first + i < na; i++) { int y = LY + i * 11 + 1; if (y < y1 && y + 11 > y0) tx_(&fM, y, 3, A[first + i].s, A[first + i].c); }
    if (aoff) { char b[16]; dk_sprintf(b, sizeof b, "-%u", aoff); txr(&fT, LY + 1, 236, b, K_AMB); }   /* scrolled back */
}
static void p_freq(int y0, int y1)
{
    for (int i = 0; i < NP; i++) {
        int y = LY + i * 15;
        if (y >= y1 || y + 15 <= y0) continue;
        bool s = C.sel == i, cur = C.pre[i] && C.pre[i] == C.f10;
        if (s) rrect(2, y, 236, 14, 3, K_SEL);
        char b[24];
        dk_sprintf(b, sizeof b, "%d", i + 1); tx_(&fT, y + 2, 8, b, K_DIM);
        if (C.pre[i]) { fmt_f(b, sizeof b, C.pre[i]); tx_(&fM, y + 2, 24, b, cur ? K_ACC : K_TEXT); }
        else tx_(&fT, y + 2, 24, "empty", K_DIM);
        if (cur) txr(&fT, y + 2, 234, "NOW", K_ACC);
    }
    txc(&fT, LY + NP * 15 + 4, 120, "MENU: store the frequency here   VM: scan the list", K_DIM);
}
static void draw_view(void) { draw_band(154, 172, p_tabs); draw_band(LY, 302, C.view == V_HEARD ? p_heard : C.view == V_LOG ? p_log : C.view == V_ANA ? p_ana : p_freq); }
static void draw_keys(void)
{
    gfx->canvas_open(0, 240, 302, 320, K_BG);
    gfx->hline(302, 0, 240, K_LINE);
    static const char *const KS[5][2] = { { "0-9", "FREQ" }, { "A/B", "NEXT" }, { "VM", "SCAN" }, { "*", "VIEW" }, { "#", "SPK" } };
    for (int i = 0; i < 5; i++) {
        int x = i * 48;
        if (i) gfx->vline(305, x, 12, K_LINE);
        int e = tx_(&fT, 306, x + 4, KS[i][0], K_ACC);
        tx_(&fT, 306, e + 3, KS[i][1], K_SUB);
    }
    gfx->canvas_flush();
}
static void draw_all(void)
{
    gfx->clear(K_BG);
    gfx->std_status_bar(false);
    draw_top(); draw_scope(); draw_view(); draw_keys();
}

/* ---------------- keys ---------------- */
static void step(int32_t d)
{
    int32_t f = (int32_t)C.f10 + d;
    if (f < 13600000 || f > 52000000 || !radio->rx_allowed((uint32_t)f)) return;
    C.f10 = (uint32_t)f; save_cfg(); tune(); draw_top();
}
static void next_pre(void)
{
    for (int k = 1; k <= NP; k++) {
        int i = (C.sel + k) % NP;
        if (C.pre[i]) { C.sel = (uint8_t)i; C.f10 = C.pre[i]; save_cfg(); tune(); return; }
    }
}
static void key(uint8_t type, uint8_t k)
{
    if (type == EV_ENC) { if (C.view == V_FREQ) { C.sel = (uint8_t)((C.sel + (k == K_ENC_CW ? 1 : NP - 1)) % NP); draw_view(); } else step(k == K_ENC_CW ? 1250 : -1250); return; }
    if (type == EV_LONG && k == K_STAR && dv) {                   /* 1.8: the Dock's REG_43 field test on / off (analysis lines R43 ...) */
        static uint8_t on; on ^= 1;
        int r = dv->set(CEC_DVP_R43TEST, on);
        dk_log("dvscan: r43test %u (%d)", on, r);
        if (r == 0) { C.view = V_ANA; save_cfg(); draw_view(); draw_keys(); }
        return;
    }
    if (type != EV_PRESS && type != EV_REPEAT) return;
    int dg = keys->digit(k);
    uint32_t f = 0; int fr = CEC_FE_NONE;
    if (nent) fr = cec_fe_key(&FE, k, &f);
    else if (dg >= 0 && type == EV_PRESS) { cec_fe_begin(&FE, dg); fr = CEC_FE_EDIT; }
    if (fr != CEC_FE_NONE) {
        if (fr == CEC_FE_DONE) {
            if (radio->rx_allowed(f)) { C.f10 = f; C.scan = 0; save_cfg(); tune(); } else dk_log("dvscan: %lu not allowed", (unsigned long)f);
        }
        draw_top();
        return;
    }
    switch (k) {
    case K_UP: case K_DOWN:
        if (C.view == V_FREQ) { C.sel = (uint8_t)((C.sel + (k == K_DOWN ? 1 : NP - 1)) % NP); draw_view(); }
        else if (C.view == V_ANA) {                               /* work30: scroll the analysis lines (the encoder still tunes) */
            int mx = na > NAV ? na - NAV : 0, o = aoff + (k == K_UP ? 1 : -1);
            aoff = (uint8_t)(o < 0 ? 0 : o > mx ? mx : o); draw_view();
        }
        else step(k == K_UP ? 1250 : -1250);
        break;
    case K_LEFT: case K_RIGHT: step(k == K_RIGHT ? 625 : -625); break;
    case K_AB: C.scan = 0; next_pre(); draw_top(); if (C.view == V_FREQ) draw_view(); break;
    /* work18 key rule: VM = start / stop (the scan), # = the option (the speaker), MENU = OK (store in the FREQ view) */
    case K_VM: C.scan ^= 1; save_cfg(); if (C.scan) next_pre(); draw_top(); if (C.view == V_FREQ) draw_view(); dk_log("dvscan: scan %u", C.scan); break;
    case K_HASH:                                                  /* work30: VOICE -> RAW -> OFF (VOICE only when the firmware has it) */
        C.mon = (uint8_t)(C.mon == SPK_VOICE ? SPK_RAW : C.mon == SPK_RAW ? SPK_OFF : s_vok ? SPK_VOICE : SPK_RAW);
        if (C.mon != SPK_VOICE) voice_stop();
        save_cfg(); spk_apply(); draw_band(154, 172, p_tabs); dk_log("dvscan: speaker %u", C.mon); break;
    case K_STAR: C.view = (uint8_t)((C.view + 1u) % V_N); save_cfg(); draw_view(); draw_keys(); dk_log("dvscan: view %s", VIEW_S[C.view]); break;
    case K_MENU:
        if (C.view == V_FREQ) { C.pre[C.sel] = C.f10; save_cfg(); draw_view(); dk_log("dvscan: store %u = %lu", C.sel, (unsigned long)C.f10); }
        else if (C.view == V_ANA) { na = 0; aoff = 0; draw_view(); dk_log("dvscan: analysis cleared"); }
        break;
    case K_EXIT: dk->quit(); break;                                /* an open entry took EXIT above */
    case K_SIDE_B: dk->quit(); break;
    default: break;
    }
}

/* ---------------- tick ---------------- */
static void tick(void)
{
    uint32_t now = dk->millis();
    if (dvret) {                                                  /* no decoder: the meter still lives, the reason stays on screen */
        if (now - t_rs >= 500u) { t_rs = now; rssi = radio->rx_rssi(); draw_top(); }
        return;
    }
    if (s_vok && C.mon == SPK_VOICE) voice_task();
    if (now - t_ev >= 100u) {
        t_ev = now;
        static cec_dv_ev_t e[8];                                  /* in the app's RAM: the Dock checks it (the stack is not) */
        int n = dv->events(e, 8);                                 /* work30: 8 (the analysis lines come several at once) */
        for (int i = 0; i < n; i++) on_ev(&e[i]);
        if (n) { dirty |= D_VIEW; t_st = 0; }
    }
    if (now - t_st >= 250u) {
        t_st = now;
        dv->state(&st);
        uint32_t sig = (uint32_t)st.proto * 7u + st.active * 131u + st.sig / 8u * 977u + st.cc * 13u + st.frames * 3u;
        if (sig != st_sig) { st_sig = sig; dirty |= D_TOP; }
        if (st.proto || st.active) t_act = now;
        for (int i = 0; i < nh; i++)                              /* YSF / P25 have no end: off when no longer heard */
            if (H[i].on && (H[i].proto == CEC_DV_YSF || H[i].proto == CEC_DV_P25) && st.proto != H[i].proto) { H[i].on = 0; H[i].t1 = now; dirty |= D_VIEW; }
        static uint32_t t_lg; if (now - t_lg >= 10000u) { t_lg = now; dk_log("dvscan: st proto %u sig %u fr %lu err %lu lvl %d rssi %u", st.proto, st.sig, (unsigned long)st.frames, (unsigned long)st.errors, st.level, rssi); }
    }
    if (now - t_sc >= 250u) { t_sc = now; if (dv->scope(sc, 128) == 128) dirty |= D_SCOPE; }
    if (now - t_rs >= 500u) { t_rs = now; rssi = radio->rx_rssi(); }
    if (C.scan && now - t_act > 3000u && now - t_scan > 1200u) { next_pre(); dirty |= D_TOP | (C.view == V_FREQ ? D_VIEW : 0); }
    if (now - t_sec >= 1000u) { t_sec = now; dirty |= D_TOP | (C.view == V_HEARD ? D_VIEW : 0); if (dk->backlight_wake && (st.active || C.scan)) dk->backlight_wake(); }
    /* one part a tick: a long tick holds the main loop (the Dock decodes there from its 340 ms audio ring) */
    if (dirty & D_TOP) { dirty &= (uint8_t)~D_TOP; draw_top(); }
    else if ((dirty & D_VIEW) && now - t_view >= (C.mon == SPK_VOICE ? 800u : 400u)) {
        dirty &= (uint8_t)~D_VIEW; t_view = now; draw_view();     /* VOICE: slower redraw - play synth + ANALYZE starved DV before */
    }
    else if (dirty & D_SCOPE) { dirty &= (uint8_t)~D_SCOPE; draw_scope(); }
}
static void on_exit(void)
{
    voice_stop();
    if (dv) dv->stop();
    radio->rx_off();
    save_cfg();
    dk_log("dvscan: exit");
}
static void on_event(uint32_t ev, uint32_t arg) { (void)arg; if (ev == CEC_AE_RESUME) draw_all(); }
static const cec_app_cb_t CB = { .key = key, .tick = tick, .exit = on_exit, .event = on_event };

const void *dock_main(int entry)
{
    (void)entry;
    dk_modules();
    font->open_asset(&fT, ASSET_T10_OFF); font->open_asset(&fU, ASSET_U12_OFF); font->open_asset(&fU15, ASSET_U15_OFF);
    font->open_asset(&fM, ASSET_M10_OFF); font->open_asset(&fMid, ASSET_F22_OFF);
    if (!dk->data_read(0, &C, sizeof C) || C.magic != CFG_MAGIC) {
        memset(&C, 0, sizeof C);
        C.magic = CFG_MAGIC; C.f10 = PRE0[0];
        for (int i = 0; i < NP; i++) C.pre[i] = PRE0[i];
    }
    C.view %= V_N; C.sel %= NP; C.mon %= 3; C.scan &= 1;
    if (!C.f10 || !radio->rx_allowed(C.f10)) C.f10 = PRE0[0];
    s_dvd = dk->launch_arg ? dk->launch_arg() : 0;               /* 2026-12-10: started by the Dock's DV Detect (Setting > D-STAR Decoder) */
    if (s_dvd & 0x80000000u) {
        uint32_t f = s_dvd & 0x7FFFFFFFu;
        if (radio->rx_allowed(f)) C.f10 = f;                      /* its frequency, not the scan list; the voice on */
        C.scan = 0; C.mon = SPK_VOICE; C.view = V_ANA;
        dk_log("dvscan: from DV Detect %lu", (unsigned long)C.f10);
    }
    t0 = dk->millis();
    if (!dv) dvret = -7;
    else if (dv->mem_bytes() > sizeof pool) { dvret = -2; dk_log("dvscan: needs %lu B", (unsigned long)dv->mem_bytes()); }
    else {
        dvret = dv->start(pool, sizeof pool);
        s_vok = dv->h.ver >= 2 && dv->voice && audio;             /* a Dock before 2026-12-10 decodes no frames out */
        dva_init(s_ambe);
        if (!s_vok && C.mon == SPK_VOICE) C.mon = SPK_OFF;
        spk_apply(); dk_log("dvscan: analysis %d voice %d", dv->set(CEC_DVP_LOG, 1), s_vok);
    }
    tune();
    dk_log("dvscan: start %d mem %lu f %lu", dvret, dv ? (unsigned long)dv->mem_bytes() : 0ul, (unsigned long)C.f10);
    draw_all();
    return &CB;
}
