/* talk.c - see talk.h (GPL-3.0) */
#include "talk.h"
#include <string.h>

char t_my[12];
static tmsg_t M[T_MSGS];
static tstn_t S[T_STNS];
static uint8_t head, cnt, ns;                  /* head: the newest */

void talk_clear(void) { memset(M, 0, sizeof M); memset(S, 0, sizeof S); head = cnt = ns = 0; }
int talk_count(void) { return cnt; }
tmsg_t *talk_msg(int i) { return i < 0 || i >= cnt ? 0 : &M[(head + T_MSGS - i) % T_MSGS]; }
tmsg_t *talk_add(void)
{
    head = (uint8_t)((head + 1) % T_MSGS); if (cnt < T_MSGS) cnt++;
    tmsg_t *m = &M[head]; memset(m, 0, sizeof *m); m->cmd = -1; return m;
}
static void cat(char *d, size_t max, const char *s) { size_t n = strlen(d); while (*s && n + 1 < max) d[n++] = *s++; d[n] = 0; }
static void cpy(char *d, const char *s) { d[0] = 0; cat(d, 12, s); }

int stn_count(void) { return ns; }
tstn_t *stn_get(int i) { return i < 0 || i >= ns ? 0 : &S[i]; }
tstn_t *stn_find(const char *c) { for (int i = 0; i < ns; i++) if (!strcmp(S[i].call, c)) return &S[i]; return 0; }
static tstn_t *stn_heard(const char *c, uint16_t hz, int8_t snr, uint32_t ms)
{
    if (!c[0] || c[0] == '@' || c[0] == '<' || c[0] == '?' || !strcmp(c, t_my)) return 0;
    tstn_t v; tstn_t *s = stn_find(c); int at = s ? (int)(s - S) : ns < T_STNS ? ns++ : T_STNS - 1;
    if (s) v = *s; else { memset(&v, 0, sizeof v); cpy(v.call, c); v.rep = JS8_NONUM; }
    v.hz = hz; v.snr = snr; v.ms = ms; if (v.n < 255) v.n++;
    memmove(S + 1, S, (size_t)at * sizeof S[0]); S[0] = v;
    return &S[0];
}
static bool grid_ok(const char *g)
{
    return g[0] >= 'A' && g[0] <= 'R' && g[1] >= 'A' && g[1] <= 'R' && g[2] >= '0' && g[2] <= '9' && g[3] >= '0' && g[3] <= '9';
}
static void num(char *d, int v)                /* " +05" */
{
    char b[5] = { ' ', v < 0 ? '-' : '+', 0, 0, 0 }; if (v < 0) v = -v;
    b[2] = (char)('0' + v / 10); b[3] = (char)('0' + v % 10); cat(d, T_TXT, b);
}
static void finish(tmsg_t *m)                  /* the last frame is there */
{
    m->fl &= (uint8_t)~F_OPEN;
    if (js8_cmd_checked(m->cmd) && !(m->fl & F_PART) && m->text[m->cut]) m->fl |= js8_checksum(m->text + m->cut) ? F_SUM : F_BAD;
    tstn_t *s = stn_find(m->from);
    if (s && m->cmd == JS8_C_GRID && grid_ok(m->text + m->cut)) memcpy(s->grid, m->text + m->cut, 4);
}

tmsg_t *talk_frame(const js8_frame_t *f, uint16_t hz, int8_t snr, uint32_t ms, uint16_t tod, uint32_t slot, uint16_t tol, bool *done)
{
    js8_msg_t u; tmsg_t *m = 0; tstn_t *s;
    *done = false;
    js8_unpack(f, &u);
    if (u.kind == JS8_K_DATA && !u.text[0]) return 0;
    if (!(f->type & JS8_T_FIRST)) for (int i = 0; i < cnt && !m; i++) {        /* the message it goes on with */
        tmsg_t *q = talk_msg(i); int d = (int)q->hz - hz;
        if ((q->fl & (F_OPEN | F_MINE)) == F_OPEN && d <= tol && -d <= tol && ms - q->ms < slot * 5u / 2u) m = q;
    }
    if (!m) {
        m = talk_add(); m->tod = tod; m->fl = F_OPEN | F_NEW | (f->type & JS8_T_FIRST ? 0 : F_PART);
        if (m->fl & F_PART) for (int i = 0; i < ns; i++) {                     /* the start is lost: the station last heard on this frequency */
            int d = (int)S[i].hz - hz;
            if (d <= tol && -d <= tol && ms - S[i].ms < 300000u) { cpy(m->from, S[i].call); break; }
        }
    }
    bool gap = m->nfr && ms - m->ms > slot * 3u / 2u;
    m->hz = hz; m->snr = snr; m->ms = ms; m->nfr++;
    switch (u.kind) {
    case JS8_K_HB: case JS8_K_CQ:
        cpy(m->from, u.from); cpy(m->to, u.kind == JS8_K_HB ? "@HB" : "@ALLCALL");
        cat(m->text, T_TXT, u.kind == JS8_K_HB ? "HEARTBEAT" : js8_cq_text(u.cq));
        if (u.grid[0]) { cat(m->text, T_TXT, " "); cat(m->text, T_TXT, u.grid); }
        break;
    case JS8_K_CALL: cpy(m->from, u.from); break;
    case JS8_K_DIR: case JS8_K_CDIR:
        if (u.from[0] && u.from[0] != '<') cpy(m->from, u.from);
        if (u.to[0] != '<') cpy(m->to, u.to);
        m->cmd = u.cmd; m->text[0] = 0; cat(m->text, T_TXT, js8_cmd_text(u.cmd));
        if (u.num != JS8_NONUM && (u.cmd == JS8_C_SNR || u.cmd == JS8_C_HBSNR)) num(m->text, u.num);
        if (js8_cmd_checked(u.cmd) || u.cmd == JS8_C_GRID) cat(m->text, T_TXT, " ");
        m->cut = (uint8_t)strlen(m->text);
        break;
    default: {
        const char *t = u.text;
        if (gap) cat(m->text, T_TXT, " ~ ");                                   /* a frame between is lost */
        if (!m->from[0] && m->nfr == 1) {                                      /* "KD8CEC: HELLO" */
            const char *c = strchr(t, ':');
            if (c && c - t > 2 && c - t < 12 && c[1] == ' ') { char w[12]; memcpy(w, t, (size_t)(c - t)); w[c - t] = 0; if (js8_valid_call(w)) { cpy(m->from, w); t = c + 2; } }
        }
        cat(m->text, T_TXT, t);
        break; }
    }
    if ((s = stn_heard(m->from, hz, snr, ms)) != 0) {
        if (u.grid[0]) memcpy(s->grid, u.grid, 4);
        if (m->to[0] && !strcmp(m->to, t_my) && (u.cmd == JS8_C_SNR || u.cmd == JS8_C_HBSNR) && u.num != JS8_NONUM) s->rep = u.num;
    }
    if (m->to[0] && !strcmp(m->to, t_my)) m->fl |= F_TOME;
    if (f->type & JS8_T_LAST) { finish(m); *done = true; }
    return m;
}
void talk_tick(uint32_t now, uint32_t slot)
{
    for (int i = 0; i < cnt; i++) { tmsg_t *m = talk_msg(i); if ((m->fl & (F_OPEN | F_MINE)) == F_OPEN && now - m->ms > slot * 7u / 2u) m->fl = (uint8_t)((m->fl & ~F_OPEN) | F_PART); }
}
