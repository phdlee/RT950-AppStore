/*
 * JS8CALL for the RT-950 Pro - keyboard to keyboard contacts with the weak signal mode JS8 (compatible with JS8Call).
 * Copyright (C) 2026 KD8CEC. The message formats, the code tables and the word list come from JS8Call (C) 2018 Jordan Sherer KN4CRD
 * and others, so this program is free software under the GNU General Public License version 3 or later: see LICENSE.
 *
 * js8lib/   the modem: receive engine (all signals of the band at once, no slot clock needed), code, messages, word list
 * talk.c    frames -> messages, stations heard
 * kbd.c     only with `make WITH_KBD=1`: the CEC Keyboard built in, receiving goes on while the operator types
 * main.c    receiver, slot clock, transmission, screens
 *
 * Transmission: the Dock's FT8 transmitter (ftx->tx_start) sends 79 tones of 160 ms, 6.25 Hz apart, by moving the carrier - that is JS8
 * Normal. The 100 ms / 50 ms symbols of Fast / Turbo need a timer an app does not have: these speeds are receive only.
 */
#include "cec_sdk.h"
#include "js8lib/js8_rx.h"
#include "js8lib/js8_msg.h"
#include "talk.h"

#define K_BG     RGB565(4, 7, 12)
#define K_CARD   RGB565(12, 18, 28)
#define K_CARD2  RGB565(22, 33, 48)
#define K_LINE   RGB565(34, 48, 66)
#define K_TEXT   RGB565(236, 242, 248)
#define K_SUB    RGB565(146, 160, 178)
#define K_DIM    RGB565(86, 100, 120)
#define K_ACC    RGB565(60, 200, 255)
#define K_AMB    RGB565(255, 184, 48)
#define K_RED    RGB565(255, 72, 72)
#define K_GRN    RGB565(72, 220, 120)
#define K_MINE   RGB565(14, 74, 116)
#define K_SEL    RGB565(24, 58, 84)

/* ---------------- settings, phrases (data area, 4 KB + the keyboard's words) ---------------- */
#define NB 12
static const uint32_t DIAL[NB] = { 184350u, 357800u, 536300u, 707800u, 1013000u, 1407800u, 1810400u, 2107800u, 2492200u, 2807800u, 5031800u, 14417800u };
static const char *const BAND_S[NB] = { "160m", "80m", "60m", "40m", "30m", "20m", "17m", "15m", "12m", "10m", "6m", "2m" };
static const char *const SPEED_S[JS8_NMODE] = { "NORMAL", "FAST", "TURBO" };
#define MAGIC 0x3153384Au                      /* "J8S1" */
typedef struct { uint32_t magic; uint8_t band, speed, follow, ext_kbd; uint16_t tx_hz; uint8_t slow, pad; int16_t cal[NB]; char call[12], grid[8]; } cfg_t;
static cfg_t C;
#define NPH 10
#define PHL 64
#define PH_OFF 256u
#define INFO_OFF (PH_OFF + NPH * PHL)
static const char *const PH_DEF[NPH + 1] = { "SNR #S", "HELLO, THANKS FOR THE CALL", "NAME IS ... QTH ... #G", "RIG IS RT-950 PRO 10W", "SNR?", "HW CPY?", "QSL? AGN PSE",
    "RR FB, TNX FOR THE INFO", "TNX QSO, BEST 73", "73", "RT-950 PRO 10W, JS8CALL ON THE RADIO" };      /* the last: the answer to INFO? */

static cec_font_t fS, fM, fL, fN, fB;
static uint8_t fw[95];                         /* widths of fM */
static js8rx_t R;
static js8_build_t B;
static char tbuf[JS8_TXMAX];                   /* the keyboard's text */
static cec_input_req_t kreq;
enum { E_TYPE, E_PHRASE, E_CALL, E_GRID, E_INFO };
#ifdef WITH_KBD
const cec_input_cb_t *kbd_embedded(void);
static const cec_input_cb_t *kb;               /* the built-in keyboard is open: our tick goes on */
#else
#define kb 0
#endif
#ifdef WITH_KBD
#define KB_RESTS C.ext_kbd                     /* the Dock stops the app while another keyboard is open */
#else
#define KB_RESTS 1
#endif
static uint8_t kwhat, kext, kidx;              /* kext: the keyboard is open (the radio's own or a keyboard package): the Dock calls no tick of ours */

enum { P_QSO, P_BAND, P_HEARD, P_SETUP, P_N };
static const char *const PAGE_S[P_N] = { "QSO", "BAND", "HEARD", "SETUP" };
static uint8_t page, sheet, sel[P_N], ssel, top, stop_;
static int16_t scr;                            /* QSO page: scrolled up, pixels */
static char dx[12];                            /* the station worked */
static char toast[40]; static uint32_t toast_t;
static uint8_t autor, hb_min; static uint32_t hb_t, auto_t;
static uint32_t t_bar, t_stat, t_body;
static uint8_t dirty; enum { D_TOP = 1, D_TABS = 2, D_BODY = 4, D_STAT = 8, D_KEYS = 16, D_ALL = 31 };

/* ---------------- small helpers ---------------- */
static const char *mycall(void) { const char *c = gps->my_call(); return c && c[0] && strcmp(c, "N0CALL") && strcmp(c, "NOCALL") ? c : C.call; }
static void mygrid(char g[5]) { if (!gps->my_grid(g)) { memcpy(g, C.grid, 4); g[4] = 0; } }
static void clock_(void) { if (dk->cpu_clock) dk->cpu_clock(C.slow ? 120 : 240); }        /* 240 MHz: time enough for a full band in TURBO */
static void cfg_save(void) { dk->data_write(0, &C, sizeof C); }
static void say(const char *s) { strncpy(toast, s, sizeof toast - 1); toast_t = dk->millis(); dirty |= D_STAT; dk_log("js8: %s", s); }
static void ph_read(int i, char *o)
{
    if (!dk->data_read(PH_OFF + (uint32_t)(i * PHL), o, PHL) || (uint8_t)o[0] == 0xFF || !o[0]) { strncpy(o, PH_DEF[i], PHL - 1); }
    o[PHL - 1] = 0;
}
static bool is_grid(const char *s) { return s[0] >= 'A' && s[0] <= 'R' && s[1] >= 'A' && s[1] <= 'R' && s[2] >= '0' && s[2] <= '9' && s[3] >= '0' && s[3] <= '9'; }
static int dist_km(const char *a, const char *b, int *deg)     /* -1 = not known */
{
    if (!is_grid(a) || !is_grid(b)) return -1;
    const float r = 0.0174533f;
    float lo1 = ((float)(a[0] - 'A') * 20.0f + (float)(a[2] - '0') * 2.0f) * r, la1 = ((float)(a[1] - 'A') * 10.0f - 89.5f + (float)(a[3] - '0')) * r;
    float lo2 = ((float)(b[0] - 'A') * 20.0f + (float)(b[2] - '0') * 2.0f) * r, la2 = ((float)(b[1] - 'A') * 10.0f - 89.5f + (float)(b[3] - '0')) * r;
    float dl = lo2 - lo1, c = mathf->sinf(la1) * mathf->sinf(la2) + mathf->cosf(la1) * mathf->cosf(la2) * mathf->cosf(dl);
    c = c > 1.0f ? 1.0f : c < -1.0f ? -1.0f : c;
    float y = mathf->sinf(dl) * mathf->cosf(la2), x = mathf->cosf(la1) * mathf->sinf(la2) - mathf->sinf(la1) * mathf->cosf(la2) * mathf->cosf(dl);
    *deg = ((int)(mathf->atan2f(y, x) / r) + 360) % 360;
    return (int)(6371.0f * mathf->acosf(c));
}
static void age_s(uint32_t ms, char *o) { uint32_t s = (dk->millis() - ms) / 1000u; if (s < 60u) dk->snprintf(o, 8, "%us", (unsigned)s); else if (s < 3600u) dk->snprintf(o, 8, "%um", (unsigned)(s / 60u)); else dk->snprintf(o, 8, "%uh", (unsigned)(s / 3600u % 100u)); }
/* a phrase with its fill-ins: #C their call, #S their signal, #M my call, #G my locator, #I my info text */
static void expand(const char *p, char *o, int max)
{
    int n = 0; char w[PHL]; tstn_t *s = dx[0] ? stn_find(dx) : 0;
    for (; *p && n < max - 1; p++) {
        if (*p != '#' || !p[1] || !strchr("CSMGIcsmgi", p[1])) { o[n++] = *p; continue; }
        w[0] = 0;
        switch (*++p & 0x5F) {
        case 'C': strcpy(w, dx[0] ? dx : "ALL"); break;
        case 'S': if (s) dk->snprintf(w, 8, "%c%02d", s->snr < 0 ? '-' : '+', s->snr < 0 ? -s->snr : s->snr); break;
        case 'M': strcpy(w, t_my); break;
        case 'G': { char g[5]; mygrid(g); strcpy(w, g); break; }
        default: ph_read(NPH, w); break;
        }
        for (const char *q = w; *q && n < max - 1; q++) o[n++] = *q;
    }
    o[n] = 0; js8_clean(o);
}

/* ---------------- slot clock: ph = dk->millis() of a moment with UTC seconds 0 or 30 ---------------- */
enum { CK_FREE, CK_RX, CK_MARK, CK_UTC, CK_GPS };
static const char *const CK_S[5] = { "NO CLOCK", "RX CLOCK", "MARK", "UTC", "GPS" };
static uint32_t ph; static uint8_t ck; static uint16_t tod = 0xFFFF;
static uint32_t clk_t;
static uint32_t slot_pos(uint32_t slot) { return (dk->millis() - ph) % slot; }
static void clock_task(uint32_t now)
{
    if (now - clk_t < 1000u && clk_t) return;
    clk_t = now;
    cec_clock_t c; uint8_t o = ck;
    if (gps->h.ver >= 2 && gps->clock(&c) && c.valid) {
        uint32_t p = dk->millis() - (c.unix_s % 30u * 1000u + c.ms);
        int32_t d = (int32_t)(p - ph) % 30000; if (d > 15000) d -= 30000; if (d < -15000) d += 30000;
        if (d > 40 || d < -40) ph = p;
        while ((int32_t)(now - ph) > 60000) ph += 30000u;
        ck = c.src == CEC_CLK_GPS ? CK_GPS : CK_UTC; tod = (uint16_t)(c.unix_s / 60u % 1440u);
    } else { if (ck >= CK_UTC) ck = CK_MARK; tod = 0xFFFF; }
    if (o != ck) { dirty |= D_TOP; dk_log("js8: clock %s", CK_S[ck]); }
}
static void clock_rx(uint32_t start)                           /* a frame began then: without a better clock it sets ours */
{
    const js8_mode_t *m = &JS8_MODE[C.speed];
    if (ck >= CK_UTC) return;
    int32_t sl = m->slot_ms, d = (int32_t)(start - m->delay_ms - ph) % sl;
    if (d > sl / 2) d -= sl;
    if (d < -sl / 2) d += sl;
    ph += (uint32_t)(ck == CK_FREE ? d : d / 4);
    if (ck == CK_FREE) { ck = CK_RX; dirty |= D_TOP; dk_log("js8: clock from a signal"); }
}

/* ---------------- receiver ---------------- */
#define SI_VOL 40
static uint8_t si_on, si_pwr;
static uint16_t rssi;                          /* dBm + 160 */
static uint32_t dial(void) { return DIAL[C.band]; }
static bool tx_band(void) { return C.band >= 6 && radio->tx_allowed(dial()); }      /* 17 m and up: the Dock's FT8 / JS8 transmit bands */
static void rx_setup(void)                                     /* below 30 MHz the Si4732 in USB, above the BK4829 */
{
    if (dk->version >= 11 && dk->forecast_score) (void)dk->forecast_score(dial() * 10u);
    if (dial() < 3000000u && bcast && bcast->ssb_ready()) {
        radio->rx_off();
        if (!si_pwr) { bcast->power_up(SI_USB, 2); si_pwr = 1; }
        si_on = 1;
        bcast->set_prop(0x0101, (uint16_t)(2u | (1u << 4) | (1u << 12) | (1u << 15)));      /* 3 kHz, sideband cutoff, AVC, AFC off */
        uint8_t agc[3] = { 0x48, 0, 0 }; bcast->cmd(agc, 3);
        bcast->audio(SI_USB); bcast->volume(SI_VOL); bcast->set_prop(0x4001, 0);
        uint32_t hz = dial() * 10u;
        bcast->tune(SI_USB, (uint16_t)(hz / 1000u), true); bcast->bfo((int16_t)(hz % 1000u));
    } else {
        if (si_on) { if (bcast->h.ver >= 4) bcast->audio(-1); else { bcast->power_down(); si_pwr = 0; } si_on = 0; }
        radio->rx_tune(dial(), RX_DSB);
    }
}
static const uint16_t *volatile a_p; static volatile uint32_t a_n, a_ms;       /* the newest block of audio (2048 samples) */
static void a_cb(const uint16_t *s, int n) { (void)n; a_p = s; a_n++; a_ms = dk->millis(); }
static const uint16_t *b_p; static uint32_t b_n; static int b_i = 2048;         /* the block being used */
static uint32_t off; static uint8_t off_ok;                    /* dk->millis() - stream time */
static int32_t a_dc = 2048 << 12;
static uint32_t n_lost, n_dec, t_max;
static void focus(void) { tstn_t *s = dx[0] ? stn_find(dx) : 0; js8rx_focus(&R, s ? s->hz : 0); }
static void engine(void)
{
    js8rx_begin(&R, C.speed); b_i = 2048; b_n = a_n; off_ok = 0; focus();
    dk_log("js8: rx %s %s dial %lu %s", BAND_S[C.band], SPEED_S[C.speed], (unsigned long)dial(), si_on ? "Si4732" : "BK4829");
}

/* ---------------- transmission ---------------- */
enum { X_OFF, X_BUILD, X_WAIT, X_ON };
static uint8_t xs, xf;                         /* state, the frame that is sent / comes next */
static tmsg_t *xm;                             /* its message in the list */
static uint32_t x_an;                          /* a_n when the transmission began */
static uint8_t x_auto;
static uint16_t tx_audio(void) { int a = (int)C.tx_hz - C.cal[C.band]; return (uint16_t)(a < 250 ? 250 : a > 2750 ? 2750 : a); }
static void tx_drop(const char *why)
{
    if (ftx && ftx->tx_busy()) ftx->tx_abort();
    if (xm && (xm->fl & F_MINE)) xm->fl = (uint8_t)((xm->fl & ~(F_WAIT | F_OPEN)) | F_BAD);
    if (xs) say(why);
    xs = X_OFF; xm = 0; dirty |= D_ALL;
}
static bool send(const char *to, const char *text, bool automatic)
{
    char t[T_TXT], g[5];
    strncpy(t, text, sizeof t - 1); t[sizeof t - 1] = 0; js8_clean(t);
    if (!t_my[0]) { say("set your call first: SETUP"); return false; }
    if (!tx_band()) { say("receive only here: 17 m and up can send"); return false; }
    if (xs) { if (automatic) return false; say("still sending: EXIT stops it"); return false; }
    if (strlen(t) > JS8_TXMAX - 14) { say("too long"); return false; }
    mygrid(g);
    if (!js8_build_begin(&B, t_my, g, to, t, JS8_NORMAL)) { say("this cannot be sent"); return false; }
    xm = talk_add(); strcpy(xm->from, t_my); strcpy(xm->to, to[0] ? to : !strncmp(t, "HB", 2) ? "@HB" : "@ALLCALL"); strncpy(xm->text, t, T_TXT - 1);
    xm->fl = F_MINE | F_OPEN | F_WAIT; xm->ms = dk->millis(); xm->tod = tod; xm->hz = C.tx_hz;
    xs = X_BUILD; xf = 0; x_auto = automatic; scr = 0; dirty |= D_ALL;
    if (ck == CK_FREE) say("no clock: 0 = a slot starts now");
    dk_log("js8: send '%s' to '%s'", t, to);
    return true;
}
static bool dx_busy(void)                      /* the partner's message goes on: our first frame waits for its end */
{
    for (int i = 0; dx[0] && i < talk_count(); i++) { tmsg_t *m = talk_msg(i); if ((m->fl & (F_OPEN | F_MINE)) == F_OPEN && !strcmp(m->from, dx) && dk->millis() - m->ms < 31000u) return true; }
    return false;
}
static void tx_task(void)
{
    if (xs == X_BUILD && js8_build_step(&B, 6)) {
        if (!B.n) { tx_drop("too long"); return; }
        xs = X_WAIT; dirty |= D_STAT; dk_log("js8: %u frames", B.n);
    } else if (xs == X_WAIT) {
        uint32_t p = slot_pos(15000u);
        if (ck != CK_FREE && p >= 480u && p < 1400u && (xf || !dx_busy())) {
            uint8_t t[79]; js8_encode(&B.f[xf], JS8_NORMAL, t);
            if (si_on) bcast->set_prop(0x4001, 3);
            if (!ftx->tx_start(FTX_FT8, t, dial(), tx_audio())) { if (si_on) bcast->set_prop(0x4001, 0); tx_drop("the radio refused to transmit"); return; }
            xs = X_ON; x_an = a_n; xm->fl &= (uint8_t)~F_WAIT; xm->nfr = (uint8_t)(xf + 1); dirty |= D_STAT | D_TOP | D_BODY | D_KEYS;
            dk_log("js8: tx %u/%u at %lu ms, audio %u", xf + 1, B.n, (unsigned long)p, C.tx_hz);
        }
    } else if (xs == X_ON && !ftx->tx_busy()) {
        if (si_on) bcast->set_prop(0x4001, 0); else radio->rx_tune(dial(), RX_DSB);
        js8rx_jump(&R, (a_n - x_an) * 2048u); b_n = a_n; b_i = 2048;
        dirty |= D_STAT | D_TOP | D_BODY | D_KEYS;
        if (++xf < B.n) xs = X_WAIT;
        else { xs = X_OFF; xm->fl &= (uint8_t)~F_OPEN; xm->ms = dk->millis(); xm = 0; dk_log("js8: sent"); }
    }
}

/* ---------------- the station worked, answers ---------------- */
static void work(const char *call)
{
    strncpy(dx, call, sizeof dx - 1);
    tstn_t *s = dx[0] ? stn_find(dx) : 0;
    if (s && C.follow) C.tx_hz = s->hz < 400 ? 400 : s->hz > 2600 ? 2600 : s->hz;
    focus(); scr = 0; dirty |= D_ALL;
    if (dx[0]) dk_log("js8: partner %s at %u Hz", dx, s ? s->hz : 0); else dk_log("js8: no partner");
}
static void answer(const tmsg_t *m)                            /* AUTO on: the questions JS8Call answers by itself */
{
    char t[T_TXT]; t[0] = 0;
    switch (m->cmd) {
    case JS8_C_SNRQ: case JS8_C_HWCPY: dk->snprintf(t, sizeof t, "SNR %c%02d", m->snr < 0 ? '-' : '+', m->snr < 0 ? -m->snr : m->snr); break;
    case JS8_C_GRIDQ: { char g[5]; mygrid(g); if (g[0]) dk->snprintf(t, sizeof t, "GRID %s", g); break; }
    case JS8_C_INFOQ: case JS8_C_STATUSQ: { char p[PHL]; ph_read(NPH, p); dk->snprintf(t, sizeof t, "%s %s", m->cmd == JS8_C_INFOQ ? "INFO" : "STATUS", p); break; }
    case JS8_C_HEARQ: {
        strcpy(t, "HEARING");
        for (int i = 0, n = 0; i < stn_count() && n < 4; i++) { tstn_t *s = stn_get(i); if (strcmp(s->call, m->from)) { strcat(t, " "); strcat(t, s->call); n++; } }
        break; }
    case JS8_C_MSG: if (m->fl & F_SUM) strcpy(t, "ACK"); break;
    case JS8_C_AGNQ: for (int i = 0; i < talk_count(); i++) { tmsg_t *q = talk_msg(i); if ((q->fl & F_MINE) && !strcmp(q->to, m->from)) { strcpy(t, q->text); break; } } break;
    default: break;
    }
    if (t[0] && send(m->from, t, true)) dk_log("js8: auto answer");
}
static uint32_t beep_t;
static void got(const js8_rx_frame_t *f)
{
    bool done; uint32_t ms = f->t0_ms + off; const js8_mode_t *md = &JS8_MODE[C.speed];
    clock_rx(ms);
    tmsg_t *m = talk_frame(&f->f, f->hz, f->snr, ms, tod, md->slot_ms, (uint16_t)(md->hz100 * 3u / 200u), &done);
    n_dec++;
    if (!m) return;
    dk_log("js8: %u Hz %d %s>%s %s%s", f->hz, f->snr, m->from, m->to, m->text + (strlen(m->text) > 36 ? strlen(m->text) - 36 : 0), done ? " ." : "");
    if ((m->fl & F_TOME) && !dx[0] && m->from[0]) { work(m->from); if (page != P_QSO && !sheet) page = P_QSO; }
    if (dx[0] && !strcmp(m->from, dx)) { focus(); if (C.follow && !xs) C.tx_hz = f->hz < 400 ? 400 : f->hz > 2600 ? 2600 : f->hz; }
    if (page == P_BAND && m->nfr == 1 && sel[P_BAND]) { if (sel[P_BAND] < talk_count() - 1) sel[P_BAND]++; }     /* the picked line stays picked */
    if (done && (m->fl & F_TOME)) {
        if (dk->millis() - beep_t > 5000u) { beep_t = dk->millis(); keys->beep(); }
        if (dk->backlight_wake) dk->backlight_wake();
        if (autor) answer(m);
    }
    dirty |= D_TABS | D_BODY | D_STAT;
}
static void rx_task(void)
{
    uint32_t t0 = dk->millis();
    if (xs == X_ON) return;
    for (int k = 0; k < 8; k++) {
        if (b_i >= 2048) {
            uint32_t n = a_n;
            if (n == b_n) break;
            if (n - b_n > 1u) { js8rx_jump(&R, (n - b_n - 1u) * 2048u); n_lost += n - b_n - 1u; off_ok = 0; }
            b_n = n; b_p = a_p; b_i = 0;
            uint32_t o = a_ms - 213u - js8rx_ms(&R);           /* the block's first sample */
            if (!off_ok) { off = o; off_ok = 1; } else off += (uint32_t)((int32_t)(o - off) / 8);
        }
        uint32_t s0 = R.step;
        while (b_i < 2048 && R.step == s0) {
            int16_t x[64]; int n = 2048 - b_i < 64 ? 2048 - b_i : 64;
            for (int i = 0; i < n; i++) { int32_t v = ((int32_t)b_p[b_i + i] << 12) - a_dc; a_dc += v >> 10; x[i] = (int16_t)((v * 3) >> 10); }     /* without the bias of the input: it would cover the weak signals */
            b_i += js8rx_push(&R, x, n);
        }
        if (a_n - b_n > 1u) { js8rx_jump(&R, (uint32_t)(2048 - b_i)); b_i = 2048; n_lost++; }       /* too slow: the memory is used again */
        if (dk->millis() - t0 > 20u) break;
    }
    js8_rx_frame_t f; bool g;
    if (js8rx_decode(&R, &f, &g) && g) got(&f);
    t0 = dk->millis() - t0; if (t0 > t_max) t_max = t0;
}

/* ---------------- drawing ---------------- */
static int16_t by0, by1;                       /* the rows of the canvas: the glyphs come from the SPI flash, so text of other rows is left out */
static bool in_band(int y) { return y < by1 + 8 && y > by0 - 34; }
static int tw(const cec_font_t *f, const char *s) { return font->width(f, s); }
static int tx_(const cec_font_t *f, int y, int x, const char *s, uint16_t c) { return in_band(y) ? font->text(f, y, x, s, c, CEC_BG_CANVAS) : x; }
static int txr(const cec_font_t *f, int y, int xr, const char *s, uint16_t c) { if (!in_band(y)) return xr; int w = tw(f, s); tx_(f, y, xr - w, s, c); return xr - w; }
static void txc(const cec_font_t *f, int y, int xc, const char *s, uint16_t c) { if (in_band(y)) tx_(f, y, xc - tw(f, s) / 2, s, c); }
static void box(int x, int y, int w, int h, uint16_t c)
{
    static const uint8_t IN[4] = { 4, 2, 1, 1 };
    if (h < 9) { gfx->fill(y, x, w, h, c); return; }
    for (int i = 0; i < 4; i++) { gfx->hline(y + i, x + IN[i], w - 2 * IN[i], c); gfx->hline(y + h - 1 - i, x + IN[i], w - 2 * IN[i], c); }
    gfx->fill(y + 4, x, w, h - 8, c);
}
static int pill(int x, int y, const char *s, uint16_t fg, uint16_t bg) { if (!in_band(y)) return x; int w = tw(&fS, s) + 10; box(x, y, w, 14, bg); tx_(&fS, y + 1, x + 5, s, fg); return x + w + 3; }
static int wrap(const char *t, int w, uint8_t *st, int max)    /* line starts; returns the lines */
{
    int n = 1, x = 0, sp = -1; st[0] = 0;
    for (int i = 0; t[i]; i++) {
        int c = fw[(t[i] - 32) & 127] ;
        if (x + c > w) { if (n >= max) return n; int b = sp > st[n - 1] ? sp : i; st[n++] = (uint8_t)b; x = 0; for (int k = b; k < i; k++) x += fw[(t[k] - 32) & 127]; }
        x += c;
        if (t[i] == ' ') sp = i + 1;
    }
    return n;
}
static void line_(int y, int x, const char *t, int a, int e, uint16_t c) { char b[T_TXT]; int n = e - a; memcpy(b, t + a, (size_t)n); b[n] = 0; tx_(&fM, y, x, b, c); }
static uint16_t snr_c(int s) { return s >= -10 ? K_GRN : s >= -17 ? K_AMB : K_RED; }
static void snr_s(int s, char *o) { dk->snprintf(o, 8, "%+d", s); }

#define Y_TOP  20
#define Y_PRG  60
#define Y_WF   64
#define H_WF   40
#define Y_TAB  107
#define Y_BODY 126
#define Y_STAT 283
#define Y_KEY  303
static void p_top(void)
{
    char b[24]; int x;
    uint32_t f = dial();
    dk->snprintf(b, sizeof b, "%lu.%03lu", (unsigned long)(f / 100000u), (unsigned long)(f / 100u % 1000u));
    tx_(&fB, 27, 6, b, K_TEXT);
    x = pill(130, 23, BAND_S[C.band], K_BG, K_AMB);
    x = pill(x, 23, SPEED_S[C.speed], K_BG, K_ACC);
    if (autor) pill(x, 23, "AUTO", K_BG, K_GRN);
    if (xs == X_ON) { box(130, 41, 106, 14, K_RED); txc(&fS, 42, 183, "ON THE AIR", K_TEXT); }
    else {
        tx_(&fS, 42, 132, CK_S[ck], ck == CK_FREE ? K_RED : ck == CK_RX ? K_AMB : K_GRN);
        int v = ((int)rssi - 30) / 8;                          /* -130 .. -50 dBm in ten bars */
        for (int i = 0; i < 10; i++) gfx->fill(52 - i / 2, 190 + i * 5, 3, 3 + i / 2, i < v ? (i > 7 ? K_AMB : K_GRN) : K_LINE);
    }
}
static void p_tabs(void)
{
    int nb = 0, nq = 0;
    for (int i = 0; i < talk_count(); i++) { tmsg_t *m = talk_msg(i); if (m->fl & F_NEW) { if ((dx[0] && !strcmp(m->from, dx)) || (m->fl & F_TOME)) nq++; else nb++; } }
    for (int i = 0; i < P_N; i++) {
        bool on = i == page; int x = 3 + i * 59; char b[12];
        box(x, Y_TAB, 57, 16, on ? K_ACC : K_CARD2);
        int n = i == P_QSO ? nq : i == P_BAND ? nb : i == P_HEARD ? stn_count() : 0;
        if (n && !on) dk->snprintf(b, sizeof b, "%s %d", PAGE_S[i], n); else strcpy(b, PAGE_S[i]);
        txc(&fS, Y_TAB + 2, x + 28, b, on ? K_BG : i == P_QSO && nq ? K_AMB : K_SUB);
    }
}
static bool mine_dx(const tmsg_t *m) { return dx[0] && (!strcmp(m->from, dx) || ((m->fl & F_MINE) && !strcmp(m->to, dx))); }
static void p_qso(int y0, int y1)
{
    char b[40], g[5];
    if (!dx[0]) {
        box(8, 140, 224, 122, K_CARD);
        txc(&fL, 150, 120, "Nobody called yet", K_TEXT);
        txc(&fM, 180, 120, "MENU: call CQ, send a heartbeat", K_SUB);
        txc(&fM, 200, 120, "* : see who is on the band,", K_SUB);
        txc(&fM, 218, 120, "pick a station with its number", K_SUB);
        txc(&fS, 242, 120, "A call for you opens here by itself", K_DIM);
        return;
    }
    int y = Y_STAT - 3 + scr;
    for (int i = 0; i < talk_count() && y > Y_BODY + 26; i++) {                /* the newest at the bottom */
        tmsg_t *m = talk_msg(i); uint8_t st[8];
        if (!mine_dx(m)) continue;
        bool me = m->fl & F_MINE; const char *t = m->text[0] ? m->text : "...";
        int n = wrap(t, 186, st, 8), w = 0, len = (int)strlen(t);
        for (int k = 0; k < n; k++) { int v = 0; for (int j = st[k]; j < (k + 1 < n ? st[k + 1] : len); j++) v += fw[(t[j] - 32) & 127]; if (v > w) w = v; }
        char a[8], s[8]; age_s(m->ms, a);
        if (me) { if (m->fl & F_BAD) strcpy(b, "not sent"); else if (m == xm && xs == X_ON) dk->snprintf(b, sizeof b, "sending %u/%u", xf + 1, B.n); else if (m->fl & F_OPEN) strcpy(b, "waiting for the slot"); else dk->snprintf(b, sizeof b, "sent %s ago", a); }
        else { snr_s(m->snr, s); dk->snprintf(b, sizeof b, "%s dB  %s ago%s%s", s, a, m->fl & F_OPEN ? "  more..." : m->fl & F_PART ? "  incomplete" : "", m->fl & F_SUM ? "  checked" : m->fl & F_BAD ? "  errors" : ""); }
        int ws = tw(&fS, b); if (ws > w) w = ws;
        w += 14; int h = n * 16 + 18, x = me ? 236 - w : 4, yy = y - h;
        if (yy < y1 && y > y0) {
            box(x, yy, w, h, me ? (m->fl & F_BAD ? K_CARD2 : K_MINE) : K_CARD2);
            for (int k = 0; k < n; k++) line_(yy + 2 + k * 16, x + 7, t, st[k], k + 1 < n ? st[k + 1] : len, K_TEXT);
            tx_(&fS, yy + h - 14, x + 7, b, m->fl & F_BAD ? K_RED : m->fl & F_OPEN ? K_AMB : me ? K_SUB : snr_c(m->snr));
        }
        y = yy - 4;
    }
    if (y0 < Y_BODY + 24) {                                    /* the station's card over the top */
        tstn_t *s = stn_find(dx); int x, deg = 0, km;
        gfx->fill(Y_BODY, 0, 240, 24, K_BG); box(3, Y_BODY, 234, 22, K_CARD);
        x = tx_(&fL, Y_BODY + 1, 9, dx, K_AMB) + 8;
        if (s) {
            mygrid(g); b[0] = 0; char q[5]; memcpy(q, s->grid, 4); q[4] = 0;
            km = dist_km(g, q, &deg);
            if (km >= 0) dk->snprintf(b, sizeof b, "%s %d km %d°", q, km, deg); else strcpy(b, q);
            tx_(&fS, Y_BODY + 6, x, b, K_SUB);
            snr_s(s->snr, b); txr(&fM, Y_BODY + 4, 231, b, snr_c(s->snr));
        }
    }
}
static void num_tag(int y, int i) { char b[2] = { (char)('1' + i), 0 }; if (i < 9) tx_(&fS, y, 7, b, K_DIM); }
static int band_h(const tmsg_t *m) { uint8_t st[3]; return 17 + wrap(m->text[0] ? m->text : "...", 212, st, 3) * 15 + 3; }
static void p_band(int y0, int y1)
{
    if (!talk_count()) { txc(&fM, 190, 120, "Listening ...", K_SUB); txc(&fS, 210, 120, "every signal between 400 and 2600 Hz is decoded", K_DIM); return; }
    int y = Y_BODY;
    for (int i = top; i < talk_count() && y < Y_STAT - 20; i++) {
        tmsg_t *m = talk_msg(i); uint8_t st[3]; char b[36]; int h = band_h(m); bool on = i == sel[P_BAND]; const char *t = m->text[0] ? m->text : "...";
        if (y < y1 && y + h > y0) {
            box(3, y, 234, h - 2, on ? K_SEL : K_CARD);
            if (on) gfx->fill(y + 4, 3, 3, h - 10, K_ACC);
            num_tag(y + 3, i - top);
            uint16_t c = m->fl & F_MINE ? K_ACC : m->fl & F_TOME ? K_AMB : !strcmp(m->to, "@HB") ? K_SUB : !strcmp(m->to, "@ALLCALL") ? K_GRN : K_TEXT;
            int x = tx_(&fM, y + 1, 18, m->from[0] ? m->from : "?", c);
            if (m->to[0] && strcmp(m->to, "@ALLCALL") && strcmp(m->to, "@HB")) { x = tx_(&fS, y + 4, x + 5, "to", K_DIM); tx_(&fM, y + 1, x + 4, m->to, m->fl & F_TOME ? K_AMB : K_SUB); }
            if (!(m->fl & F_MINE)) { snr_s(m->snr, b); x = txr(&fS, y + 4, 231, b, snr_c(m->snr)); dk->snprintf(b, sizeof b, "%u", m->hz); txr(&fS, y + 4, x - 6, b, K_DIM); }
            int n = wrap(t, 212, st, 3), len = (int)strlen(t);
            for (int k = 0; k < n; k++) line_(y + 16 + k * 15, 18, t, st[k], k + 1 < n ? st[k + 1] : len, m->fl & F_BAD ? K_RED : on ? K_TEXT : K_SUB);
        }
        y += h;
    }
}
#define HROW 22
static void p_heard(int y0, int y1)
{
    char b[24], g[5], q[5];
    if (!stn_count()) { txc(&fM, 190, 120, "No station heard yet", K_SUB); return; }
    mygrid(g);
    for (int i = top, y = Y_BODY; i < stn_count() && y + HROW <= Y_STAT; i++, y += HROW) {
        if (y >= y1 || y + HROW <= y0) continue;
        tstn_t *s = stn_get(i); bool on = i == sel[P_HEARD], act = !strcmp(s->call, dx); int deg, km, v = (s->snr + 28) / 4;
        box(3, y, 234, HROW - 2, on ? K_SEL : K_CARD);
        if (on) gfx->fill(y + 4, 3, 3, HROW - 10, K_ACC);
        num_tag(y + 4, i - top);
        tx_(&fM, y + 2, 18, s->call, act ? K_AMB : K_TEXT);
        memcpy(q, s->grid, 4); q[4] = 0; km = dist_km(g, q, &deg);
        if (km >= 0) dk->snprintf(b, sizeof b, "%s %dkm", q, km); else strcpy(b, q);
        tx_(&fS, y + 4, 92, b, K_SUB);
        if (s->rep != JS8_NONUM) { dk->snprintf(b, sizeof b, "me %+d", s->rep); txr(&fS, y + 4, 182, b, K_GRN); }
        for (int k = 0; k < 5; k++) gfx->fill(y + 13 - k * 2, 186 + k * 4, 3, 3 + k * 2, k < v ? snr_c(s->snr) : K_LINE);
        age_s(s->ms, b); txr(&fS, y + 4, 231, b, K_DIM);
    }
}
#ifdef WITH_KBD
#define NSET 11
#else
#define NSET 10
#endif
static void set_item(int i, char *l, char *v)                  /* label, value: 40 bytes each */
{
    char g[5];
    switch (i) {
    case 0: strcpy(l, "TX audio"); dk->snprintf(v, 40, "%u Hz", C.tx_hz); break;
    case 1: strcpy(l, "TX goes to the partner's audio"); strcpy(v, C.follow ? "ON" : "OFF"); break;
    case 2: strcpy(l, "Answer questions (AUTO)"); strcpy(v, autor ? "ON" : "OFF"); break;
    case 3: strcpy(l, "Heartbeat every"); if (hb_min) dk->snprintf(v, 40, "%u min", hb_min); else strcpy(v, "OFF"); break;
    case 4: strcpy(l, "TX correction, this band"); dk->snprintf(v, 40, "%+d Hz", C.cal[C.band]); break;
    case 5: strcpy(l, "CPU clock"); strcpy(v, C.slow ? "120 MHz" : "240 MHz"); break;
    case 6: strcpy(l, "My call"); strcpy(v, t_my[0] ? t_my : "not set"); break;
    case 7: strcpy(l, "My locator"); mygrid(g); strcpy(v, g[0] ? g : "not set"); break;
    case 8: strcpy(l, "My info text"); strcpy(v, "MENU: edit"); break;
#ifdef WITH_KBD
    case 9: strcpy(l, "Keyboard"); strcpy(v, C.ext_kbd ? "the radio's" : "built in"); break;
#endif
    default: strcpy(l, "Decoded / lost blocks"); dk->snprintf(v, 40, "%lu / %lu", (unsigned long)n_dec, (unsigned long)n_lost); break;
    }
}
static void p_setup(int y0, int y1)
{
    char l[40], v[40];
    for (int i = top, y = Y_BODY; i < NSET && y + 20 <= Y_STAT; i++, y += 20) {
        if (y >= y1 || y + 20 <= y0) continue;
        bool on = i == sel[P_SETUP];
        box(3, y, 234, 18, on ? K_SEL : K_CARD);
        if (on) gfx->fill(y + 4, 3, 3, 10, K_ACC);
        set_item(i, l, v);
        tx_(&fM, y + 1, 12, l, on ? K_TEXT : K_SUB); txr(&fM, y + 1, 231, v, on ? K_AMB : K_ACC);
    }
}
/* ---- the send sheet ---- */
enum { A_TYPE, A_CQ, A_HB, A_ASK, A_LOG, A_END, A_PH };        /* A_PH + i: phrase i */
static int sheet_n(void) { return NPH + (dx[0] ? 3 : 4); }
static int sheet_act(int i)
{
    static const uint8_t T[4] = { A_CQ, A_HB, A_ASK, A_TYPE };
    if (dx[0]) return i == 0 ? A_TYPE : i <= NPH ? A_PH + i - 1 : i == NPH + 1 ? A_LOG : A_END;
    return i < 4 ? T[i] : A_PH + i - 4;
}
static void act_text(int a, char *o, int max)
{
    char p[PHL], g[5]; mygrid(g);
    if (a >= A_PH) { ph_read(a - A_PH, p); expand(p, o, max); }
    else if (a == A_CQ) dk->snprintf(o, (size_t)max, "CQ CQ CQ %s", g);
    else if (a == A_HB) dk->snprintf(o, (size_t)max, "HB %s", g);
    else strcpy(o, a == A_ASK ? "@ALLCALL SNR?" : "");
}
#define SROW 19
static void p_sheet(int y0, int y1)
{
    static const char *const AS[6] = { "Write a message ...", "Call CQ", "Send a heartbeat", "Who hears me?", "Log this contact", "End this contact" };
    char b[T_TXT];
    box(3, Y_TAB, 234, 16, K_AMB);
    dk->snprintf(b, sizeof b, "SEND TO %s", dx[0] ? dx : "EVERYBODY"); tx_(&fS, Y_TAB + 2, 10, b, K_BG);
    if (!tx_band()) txr(&fS, Y_TAB + 2, 230, "receive only band", K_BG);
    for (int i = stop_, y = Y_BODY; i < sheet_n() && y + SROW <= Y_STAT; i++, y += SROW) {
        if (y >= y1 || y + SROW <= y0) continue;
        int a = sheet_act(i); bool on = i == ssel; int x = 12;
        box(3, y, 234, SROW - 2, on ? K_SEL : K_CARD);
        if (on) gfx->fill(y + 4, 3, 3, SROW - 10, K_ACC);
        if (a >= A_PH) {
            b[0] = (char)('0' + (a - A_PH + 1) % 10); b[1] = 0; txc(&fS, y + 3, 15, b, K_ACC); x = 26;
            act_text(a, b, 40); int w = 0, k = 0; while (b[k] && w < 196) w += fw[(b[k++] - 32) & 127];
            if (b[k]) { b[k] = 0; strcat(b, ".."); }
            tx_(&fM, y + 1, x, b, on ? K_TEXT : K_SUB);
        } else {
            tx_(&fM, y + 1, x, AS[a], on ? K_AMB : K_TEXT);
            if (a >= A_CQ && a <= A_ASK) { act_text(a, b, 40); txr(&fS, y + 4, 231, b, K_DIM); }
        }
    }
}
static void p_stat(void)
{
    char b[48]; uint16_t c = K_DIM; uint32_t now = dk->millis(); b[0] = 0;
    if (toast[0] && now - toast_t < 3500u) { box(3, Y_STAT, 234, 16, K_AMB); txc(&fM, Y_STAT, 120, toast, K_BG); return; }
    if (xs == X_ON) {
        int p = ftx->tx_progress ? ftx->tx_progress() : 0;
        box(3, Y_STAT, 234, 16, K_CARD2); if (p > 4) box(3, Y_STAT, 234 * p / 100, 16, K_RED);
        dk->snprintf(b, sizeof b, "SENDING %u OF %u", xf + 1, B.n); txc(&fS, Y_STAT + 2, 120, b, K_TEXT); return;
    }
    if (xs) {
        int s = (int)((15500u - slot_pos(15000u)) % 15000u / 1000u);
        if (xs == X_BUILD) strcpy(b, "preparing ..."); else if (ck == CK_FREE) strcpy(b, "press 0 when a slot starts"); else if (!xf && dx_busy()) dk->snprintf(b, sizeof b, "waits for the end of %s's message", dx); else dk->snprintf(b, sizeof b, "%u frame%s left, next in %d s   EXIT = stop", B.n - xf, B.n - xf == 1 ? "" : "s", s);
        box(3, Y_STAT, 234, 16, K_CARD2); txc(&fS, Y_STAT + 2, 120, b, K_AMB); return;
    }
    if (dx_busy()) { dk->snprintf(b, sizeof b, "%s goes on sending ...", dx); c = K_GRN; }
    if (!b[0]) {
        if (sheet && sheet_act(ssel) == A_TYPE && KB_RESTS) strcpy(b, "receiving rests while the keyboard is open");
        else if (sheet) strcpy(b, ssel < sheet_n() && sheet_act(ssel) >= A_PH ? "# edit this phrase   1-0 send a phrase" : "1-0 send a phrase at once");
        else if (page == P_SETUP) strcpy(b, "LEFT / RIGHT change");
        else dk->snprintf(b, sizeof b, "TX %u Hz   %s", C.tx_hz, page == P_QSO ? (dx[0] ? "MENU: answer" : "MENU: send") : "1-9 or MENU: work this station");
    }
    txc(&fS, Y_STAT + 2, 120, b, c);
}
static void p_keys(void)
{
    static const char *const K1[5][2] = { { "MENU", "SEND" }, { "*", "PAGE" }, { "A/B", "BAND" }, { "#", "SPEED" }, { "V/M", "AUTO" } };
    static const char *const K2[4][2] = { { "MENU", "SEND" }, { "#", "EDIT" }, { "EXIT", "CLOSE" }, { "", "" } };
    static const char *const K3[2][2] = { { "EXIT", "STOP SENDING" }, { "*", "PAGE" } };
    const char *const (*k)[2] = xs ? K3 : sheet ? K2 : K1; int n = xs ? 2 : sheet ? 3 : 5, x = 5;
    for (int i = 0; i < n; i++) { x = tx_(&fS, Y_KEY + 2, x, k[i][0], K_ACC); x = tx_(&fS, Y_KEY + 2, x + 3, i == 0 && n == 5 && (page == P_BAND || page == P_HEARD) ? "WORK" : k[i][1], K_SUB) + 8; }
}
static void band(int y, int e)
{
    by0 = (int16_t)y; by1 = (int16_t)e;
    gfx->canvas_open(0, 240, y, e, K_BG);
    if (y < Y_PRG) p_top();
    else if (y >= Y_KEY - 1) p_keys();
    else if (y >= Y_STAT) p_stat();
    else if (sheet) p_sheet(y, e);
    else if (y < Y_BODY) p_tabs();
    else if (page == P_QSO) p_qso(y, e);
    else if (page == P_BAND) p_band(y, e);
    else if (page == P_HEARD) p_heard(y, e);
    else p_setup(y, e);
    gfx->canvas_flush();
}
static uint8_t p_i; static int16_t p_y;        /* the area and row being painted (p_y 0 = none) */
static void redraw(void)                       /* 16 rows per tick: the receiver must not wait for a whole screen */
{
    static const int16_t A[5][2] = { { Y_TOP, Y_PRG }, { Y_TAB - 1, Y_BODY }, { Y_BODY, Y_STAT }, { Y_STAT, Y_STAT + 18 }, { Y_KEY - 1, 320 } };
    static const uint8_t ORD[5] = { 1, 3, 4, 2, 0 };
    if (!p_y) for (int i = 0; i < 5; i++) if (dirty & (1u << ORD[i])) { p_i = ORD[i]; dirty &= (uint8_t)~(1u << p_i); p_y = A[p_i][0]; break; }
    if (!p_y) return;
    int e = p_y + 16 < A[p_i][1] ? p_y + 16 : A[p_i][1];
    band(p_y, e); p_y = (int16_t)(e < A[p_i][1] ? e : 0);
}
/* the waterfall: no memory for it in the app, so the newest line goes down the strip (a dark line runs ahead of it) */
static uint8_t w_y; static uint32_t w_st; static int16_t pr_x;
static void wf_clear(void) { gfx->fill(Y_PRG, 0, 240, Y_TAB - Y_PRG, K_BG); w_y = 0; pr_x = -1; }
static int hz_x(int hz) { return (hz - 400) * 240 / 2240; }
static void wf_row(void)
{
    static const uint16_t PAL[16] = { RGB565(2, 5, 14), RGB565(3, 8, 24), RGB565(4, 14, 40), RGB565(5, 22, 58), RGB565(6, 34, 80), RGB565(8, 52, 104), RGB565(10, 76, 128), RGB565(16, 108, 150),
        RGB565(30, 146, 166), RGB565(60, 184, 164), RGB565(120, 212, 130), RGB565(190, 230, 90), RGB565(244, 226, 70), RGB565(255, 190, 60), RGB565(255, 226, 170), RGB565(255, 255, 255) };
    if (R.step - w_st < (C.speed == JS8_NORMAL ? 8u : C.speed == JS8_FAST ? 12u : 24u)) return;
    w_st = R.step;
    uint8_t v[240]; uint16_t *px = (uint16_t *)(void *)v;      /* 240 bytes are 120 pixels: pushed in two halves */
    for (int h = 0; h < 2; h++) {
        uint8_t q[120]; js8rx_row(&R, q, 120, 400 + h * 1120, 400 + h * 1120 + 1120);
        for (int i = 0; i < 120; i++) px[i] = PAL[q[i] & 15];
        tstn_t *s = dx[0] ? stn_find(dx) : 0;
        for (int k = 0; k < 2; k++) {                          /* the partner's and our channel */
            if (!k && !s) continue;
            int x = hz_x(k ? C.tx_hz : s->hz) - 1 - h * 120, w = C.speed == JS8_NORMAL ? 7 : C.speed == JS8_FAST ? 10 : 19; if (k) w = 7;
            uint16_t c = k ? K_RED : K_AMB;
            if (x >= 0 && x < 120) px[x] = c;
            if (x + w >= 0 && x + w < 120) px[x + w] = c;
        }
        gfx->lcd_window(h * 120, Y_WF + w_y, h * 120 + 120, Y_WF + w_y + 1); gfx->lcd_push(px, 120);
    }
    w_y = (uint8_t)((w_y + 1) % H_WF);
    gfx->fill(Y_WF + w_y, 0, 240, 1, K_ACC);
}
static void prog(void)                                         /* the slot's time */
{
    uint32_t sl = xs ? 15000u : JS8_MODE[C.speed].slot_ms; int x = (int)(slot_pos(sl) * 240u / sl);
    uint16_t c = ck == CK_FREE ? K_LINE : xs == X_ON ? K_RED : K_ACC;
    if (x < pr_x) pr_x = -1;
    if (pr_x < 0) { gfx->fill(Y_PRG, 0, x, 2, c); gfx->fill(Y_PRG, x, 240 - x, 2, K_CARD2); } else if (x > pr_x) gfx->fill(Y_PRG, pr_x, x - pr_x, 2, c);
    pr_x = (int16_t)x;
}
static void draw_all(void) { gfx->fill(Y_TOP, 0, 240, 320 - Y_TOP, K_BG); gfx->std_status_bar(false); wf_clear(); p_y = 0; dirty = D_ALL; }

/* ---------------- typing ---------------- */
static void type_(int what, int idx, const char *title, const char *init, int max, uint16_t flags)
{
    kwhat = (uint8_t)what; kidx = (uint8_t)idx;
    strncpy(tbuf, init, sizeof tbuf - 1); tbuf[sizeof tbuf - 1] = 0;
    kreq.title = title; kreq.buf = tbuf; kreq.max = (uint16_t)max; kreq.flags = flags;
#ifdef WITH_KBD
    if (!C.ext_kbd) { kb = kbd_embedded(); gfx->fill(Y_TOP, 0, 240, 320 - Y_TOP, K_BG); kb->begin(&kreq); return; }
#endif
    if (xs) { say("still sending: EXIT stops it"); return; }        /* the next frame would miss its slot */
    kext = 1;
    if (dk->text_input(&kreq)) { kext = 0; say("the keyboard did not open"); }
}
static void typed(bool ok)
{
#ifdef WITH_KBD
    kb = 0;
#endif
    kext = 0;
    if (ok) {
        if (kwhat != E_PHRASE && kwhat != E_INFO) js8_clean(tbuf);
        if (kwhat == E_TYPE && tbuf[0]) { if (send(dx, tbuf, false)) { sheet = 0; page = P_QSO; } }
        else if (kwhat == E_PHRASE || kwhat == E_INFO) { char p[PHL]; memset(p, 0, sizeof p); strncpy(p, tbuf, PHL - 1); dk->data_write(PH_OFF + (uint32_t)((kwhat == E_INFO ? NPH : kidx) * PHL), p, PHL); dk_log("js8: phrase %u '%s'", kidx + 1, p); }
        else if (kwhat == E_CALL) { if (js8_valid_call(tbuf) && strlen(tbuf) < 12) { strcpy(C.call, tbuf); cfg_save(); strcpy(t_my, mycall()); } else say("not a call sign"); }
        else if (kwhat == E_GRID) { if (is_grid(tbuf)) { memcpy(C.grid, tbuf, 4); C.grid[4] = 0; cfg_save(); } else say("4 characters like PM36"); }
    }
    draw_all();
}

/* ---------------- keys ---------------- */
static void set_page(int p) { page = (uint8_t)p; sheet = 0; top = 0; sel[P_SETUP] = 0; scr = 0; if (p == P_BAND) sel[P_BAND] = 0; dirty |= D_TABS | D_BODY | D_STAT | D_KEYS; dk_log("js8: page %s", PAGE_S[p]); }
static void seen(void)                                         /* what is on the screen is not new any more */
{
    for (int i = 0; i < talk_count(); i++) { tmsg_t *m = talk_msg(i); if (page == P_BAND || (page == P_QSO && mine_dx(m))) m->fl &= (uint8_t)~F_NEW; }
}
static void move(int d)
{
    if (sheet) { int n = sheet_n(), v = (int)ssel + d; ssel = (uint8_t)(v < 0 ? n - 1 : v >= n ? 0 : v); if (ssel < stop_) stop_ = ssel; if (ssel > stop_ + 7) stop_ = (uint8_t)(ssel - 7); dirty |= D_BODY | D_STAT; return; }
    if (page == P_QSO) { scr = (int16_t)(scr - d * 32); if (scr < 0) scr = 0; if (scr > 600) scr = 600; dirty |= D_BODY; return; }
    int n = page == P_BAND ? talk_count() : page == P_HEARD ? stn_count() : NSET, v = (int)sel[page] + d;
    if (!n) return;
    sel[page] = (uint8_t)(v < 0 ? 0 : v >= n ? n - 1 : v);
    if (sel[page] < top) top = sel[page];
    if (page == P_HEARD) { if (sel[page] > top + 6) top = (uint8_t)(sel[page] - 6); }
    else if (page == P_SETUP) { if (sel[page] > top + 6) top = (uint8_t)(sel[page] - 6); }
    else for (;;) { int h = 0; for (int i = top; i <= sel[page]; i++) h += band_h(talk_msg(i)); if (h <= Y_STAT - Y_BODY || top == sel[page]) break; top++; }
    dirty |= D_BODY;
}
static void change(int d)                                      /* LEFT / RIGHT */
{
    static const uint8_t HBM[4] = { 0, 10, 15, 30 };
    if (page != P_SETUP || sheet) return;
    switch (sel[P_SETUP]) {
    case 0: { int v = (int)C.tx_hz + d * 25; C.tx_hz = (uint16_t)(v < 400 ? 400 : v > 2600 ? 2600 : v); break; }
    case 1: C.follow ^= 1; break;
    case 2: autor ^= 1; auto_t = dk->millis(); dirty |= D_TOP; break;
    case 3: { int i = 0; while (i < 3 && HBM[i] != hb_min) i++; hb_min = HBM[(i + d + 4) & 3]; hb_t = dk->millis(); break; }
    case 4: C.cal[C.band] = (int16_t)(C.cal[C.band] + d * 5); break;
    case 5: C.slow ^= 1; clock_(); break;
#ifdef WITH_KBD
    case 9: C.ext_kbd ^= 1; break;
#endif
    default: return;
    }
    dirty |= D_BODY | D_STAT;
}
static void log_qso(void)
{
    tstn_t *s = stn_find(dx); cec_qso_t q;
    memset(&q, 0, sizeof q);
    if (!qsolog || !s) { say("nothing to log"); return; }
    q.f10 = dial(); q.utc_s = CEC_QSO_NO_TIME; q.mode = CEC_QM_OTHER; q.src = CEC_QS_APP;
    strncpy(q.call, dx, 11); memcpy(q.grid, s->grid, 4); q.sent = s->snr; q.rcvd = s->rep == JS8_NONUM ? CEC_QSO_NO_SIG : s->rep;
    int r = qsolog->add(&q);
    say(r ? r == -1 ? "the log is full" : "not logged" : "logged"); 
}
static void do_act(int a)
{
    char t[T_TXT];
    if (a == A_TYPE) { if (!t_my[0]) { say("set your call first: SETUP"); return; } type_(E_TYPE, 0, dx[0] ? dx : "To everybody", "", JS8_TXMAX - 14, CEC_TI_UPPER); return; }
    if (a == A_LOG) { log_qso(); sheet = 0; dirty |= D_ALL; return; }
    if (a == A_END) { sheet = 0; work(""); return; }
    act_text(a, t, sizeof t);
    uint16_t o = C.tx_hz;
    if (a == A_HB) C.tx_hz = (uint16_t)(525u + dk->millis() / 7u % 18u * 25u);               /* heartbeats have their own part of the band: 500 - 1000 Hz */
    if (send(a == A_CQ || a == A_HB || a == A_ASK ? "" : dx, t, false)) { if (sheet) { sheet = 0; dirty |= D_ALL; } if (page != P_QSO && dx[0]) set_page(P_QSO); } else C.tx_hz = o;
}
static void pick(int i)                                        /* line i of the list: the station is worked */
{
    const char *c = 0;
    if (page == P_BAND) { tmsg_t *m = talk_msg(i); if (m) c = m->fl & F_MINE ? m->to : m->from; }
    else { tstn_t *s = stn_get(i); if (s) c = s->call; }
    if (!c || !c[0] || c[0] == '@') { if (c) say("no call in this line"); return; }
    work(c); set_page(P_QSO); sheet = 1; ssel = stop_ = 0; dirty |= D_ALL;
}
static void set_band(int d)
{
    if (xs) return;
    C.band = (uint8_t)((C.band + NB + d) % NB); cfg_save(); talk_clear(); work(""); rx_setup(); engine(); wf_clear(); dirty |= D_ALL;
}
static void key(uint8_t type, uint8_t k)
{
#ifdef WITH_KBD
    if (kb) { int r = kb->key(type, k); if (r) typed(r > 0); return; }
#endif
    if (type == EV_ENC) { move(k == K_ENC_CW ? 1 : -1); return; }
    int d = keys->digit(k);
    if (type == EV_LONG) {
        if (k == K_STAR) set_page(0);
        else if (k == K_AB) set_band(-1);
        else if (k == K_HASH && sheet && sheet_act(ssel) >= A_PH) { uint8_t z[PHL]; memset(z, 0xFF, sizeof z); dk->data_write(PH_OFF + (uint32_t)((sheet_act(ssel) - A_PH) * PHL), z, PHL); dirty |= D_BODY; say("the first text again"); }
        return;
    }
    if (type != EV_PRESS && type != EV_REPEAT) return;
    if (type == EV_REPEAT && k != K_UP && k != K_DOWN && k != K_LEFT && k != K_RIGHT) return;
    if (d >= 0) {
        if (sheet) { do_act(A_PH + (d + 9) % 10); return; }
        if (d == 0) { ph = dk->millis(); ck = CK_MARK; clk_t = 0; dirty |= D_TOP; say("a slot starts now"); return; }
        if (page == P_BAND || page == P_HEARD) pick(top + d - 1);
        return;
    }
    switch (k) {
    case K_UP: move(-1); break;
    case K_DOWN: move(1); break;
    case K_LEFT: change(-1); break;
    case K_RIGHT: change(1); break;
    case K_STAR: set_page((page + 1) % P_N); break;
    case K_HASH:
        if (sheet) { int a = sheet_act(ssel); if (a >= A_PH) { char p[PHL]; ph_read(a - A_PH, p); type_(E_PHRASE, a - A_PH, "#C call #S SNR #G loc #M me", p, PHL, CEC_TI_UPPER); } break; }
        if (xs) break;
        C.speed = (uint8_t)((C.speed + 1) % JS8_NMODE); cfg_save(); engine(); if (ck == CK_RX) ck = CK_FREE; wf_clear(); dirty |= D_ALL; if (C.speed) say("receive only: sending stays NORMAL"); break;
    case K_AB: set_band(1); break;
    case K_VM: autor ^= 1; auto_t = dk->millis(); dirty |= D_TOP | D_BODY; say(autor ? "AUTO: questions are answered for 1 hour" : "AUTO off"); break;
    case K_PTT: case K_MENU:
        if (sheet) { do_act(sheet_act(ssel)); break; }
        if (page == P_SETUP) {
            char g[PHL];
            if (sel[page] == 6) type_(E_CALL, 0, "My call sign", C.call, 12, CEC_TI_UPPER | CEC_TI_NOSPACE);
            else if (sel[page] == 7) { mygrid(g); type_(E_GRID, 0, "My locator (PM36)", g, 5, CEC_TI_UPPER | CEC_TI_NOSPACE); }
            else if (sel[page] == 8) { ph_read(NPH, g); type_(E_INFO, NPH, "Answer to INFO?", g, PHL - 8, CEC_TI_UPPER); }
            else change(1);
            break;
        }
        if (page == P_BAND || page == P_HEARD) { pick(sel[page]); break; }
        sheet = 1; ssel = stop_ = 0; dirty |= D_ALL; break;
    case K_EXIT:
        if (xs) { tx_drop("stopped"); if (si_on) bcast->set_prop(0x4001, 0); else radio->rx_tune(dial(), RX_DSB); break; }
        if (sheet) { sheet = 0; dirty |= D_ALL; break; }
        if (page != P_QSO) { set_page(P_QSO); break; }
        if (dx[0]) { work(""); break; }
        dk->quit(); break;
    default: break;
    }
}

/* ---------------- tick ---------------- */
static void tick(void)
{
    uint32_t now = dk->millis();
    clock_task(now);
    rx_task();
    tx_task();
#ifdef WITH_KBD
    if (kb) { if (kb->tick) kb->tick(); return; }
#endif
    if (kext) return;
    wf_row();
    if (now - t_bar >= 100u) { t_bar = now; prog(); }
    if (now - t_stat >= 1000u) {
        t_stat = now;
        talk_tick(now, JS8_MODE[C.speed].slot_ms);
        if (si_on) { uint8_t r = 0, q = 0; bool st = false, v = false; bcast->rsq(SI_AM, &r, &q, &st, &v); rssi = (uint16_t)(r + 53u); }
        else rssi = (uint16_t)(radio->rx_rssi() / 2u);
        dirty |= D_TOP | D_STAT;
        if (autor && now - auto_t > 3600000u) { autor = 0; say("AUTO off after 1 hour"); }
        if (hb_min && now - hb_t > hb_min * 60000u && !xs) { hb_t = now; char t[16]; act_text(A_HB, t, sizeof t); C.tx_hz = (uint16_t)(525u + now / 7u % 18u * 25u); (void)send("", t, true); }
        if (xs && dk->backlight_wake) dk->backlight_wake();
    }
    if (now - t_body >= 10000u) { t_body = now; if (!sheet && page != P_SETUP) dirty |= D_BODY; }       /* the ages */
    if (dirty || p_y) { if (dirty && !sheet) seen(); redraw(); }
}
static void on_exit(void)
{
    if (ftx && ftx->tx_busy()) ftx->tx_abort();
    audio->in_stop();
    if (si_pwr) { bcast->power_down(); si_pwr = si_on = 0; }
    cfg_save();
    dk_log("js8: exit, %lu decoded, lost %lu, slowest %lu ms", (unsigned long)n_dec, (unsigned long)n_lost, (unsigned long)t_max);
}
static void on_event(uint32_t ev, uint32_t arg)
{
    if (ev == CEC_AE_INPUT_DONE) typed(arg != 0);
    else if (ev == CEC_AE_RESUME && !kb) draw_all();
}
static const cec_app_cb_t CB = { .key = key, .tick = tick, .exit = on_exit, .event = on_event };

#define JSC_FILE "js8call.jsc"                   /* the word list: a separate data file in disk0 (GPL-3.0), Manager > Disk0 */
static uint16_t jsc_id;
static bool dict_rd(uint32_t o, void *b, uint32_t n) { return jsc_id && disk->read(jsc_id, o, b, n) == (int)n; }
const void *dock_main(int entry)
{
    (void)entry;
    dk_modules();
    gfx->clear(K_BG);
    if (!ftx || !audio || !radio || !font || font->h.ver < 2 || !font->open_std(&fS, CEC_FONT_S11) || !font->open_std(&fM, CEC_FONT_S14) || !font->open_std(&fL, CEC_FONT_S20) || !font->open_std(&fN, CEC_FONT_M16) || !font->open_std(&fB, CEC_FONT_M26)) {
        gfx->text(150, 10, "Connect the Manager once:", FONT16, C_BLACK, C_WHITE); gfx->text(170, 10, "the standard fonts are missing", FONT16, C_BLACK, C_WHITE);
        static const cec_app_cb_t NO = { 0 }; return &NO;
    }
    for (int i = 0; i < 95; i++) { char c[2] = { (char)(32 + i), 0 }; fw[i] = (uint8_t)font->width(&fM, c); }
    if (!dk->data_read(0, &C, sizeof C) || C.magic != MAGIC) { memset(&C, 0, sizeof C); C.magic = MAGIC; C.band = 5; C.tx_hz = 1500; C.follow = 1; cfg_save(); }
    if (C.band >= NB) C.band = 5;
    if (C.speed >= JS8_NMODE) C.speed = 0;
    if (C.tx_hz < 400 || C.tx_hz > 2600) C.tx_hz = 1500;
    C.call[11] = 0; C.grid[4] = 0;
    strncpy(t_my, mycall(), sizeof t_my - 1);
    jsc_id = disk ? disk->find_name(JSC_FILE, 0) : 0;
    if (!js8_dict_open(dict_rd)) { dk_log("js8: no word list"); say("no word list: put " JSC_FILE " in disk0"); }
    else dk_log("js8: word list %s", JSC_FILE);
    clock_();
    ph = dk->millis(); page = P_QSO;
    rx_setup();
    audio->in_start(a_cb);
    engine();
    dk_log("js8: start, call '%s' ram %u", t_my, (unsigned)sizeof R);
    draw_all();
    return &CB;
}
