/* dvhost.c - runs the Dock's DV decoder (CECRT950ProBase/src/modules/dv/dv_core.c) on a 48 kHz WAV like the radio would:
   24 kHz ADC counts around 0x5BE, 1200 counts per full scale (the emulator's ADC model). Prints the events.
   gcc -O2 -I../../../sdk/include -I../../../../CECRT950ProBase/src/modules/dv dvhost.c ../../../../CECRT950ProBase/src/modules/dv/dv_core.c -lm */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dv_core.h"

static const char *P[] = { "-", "DMR", "D-STAR", "YSF", "P25" };
static const char *K[] = { "?", "CALL", "END", "ALIAS", "TEXT", "DATA", "CSBK", "SYNC", "LOG" };

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "dvhost file.wav [gain]\n"); return 1; }
    double g = argc > 2 ? atof(argv[2]) : 1.0;
    int emu = 0; for (int i = 3; i < argc; i++) if (!strcmp(argv[i], "emu")) emu = 1;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 1;
    fseek(f, 44, SEEK_SET);
    static dv_t d; dv_init(&d);
    const char *vout = 0; static int16_t vbuf[8000 * 600]; long vn = 0;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "log")) d.logon = 1;                 /* work30: the analysis lines */
#if DV_AMBE
        if (!strncmp(argv[i], "voice=", 6)) { d.von = 1; vout = argv[i] + 6; }   /* work30: the D-STAR voice into an 8 kHz WAV */
#endif
    }
    short in[4096]; static uint16_t out[2048]; uint32_t t = 0; size_t n; long tot = 0;
    while ((n = fread(in, 2, 4096, f)) > 0) {
        int m = 0;
        for (size_t i = 0; i + 1 < n; i += 2) { double s = (in[i] + in[i + 1]) * 0.5 / 32768.0 * g; int v = 0x5BE + (int)(s * 1200); out[m++] = (uint16_t)(v < 0 ? 0 : v > 4095 ? 4095 : v); }
        tot += m; t = (uint32_t)(tot / 24);
        if (emu) {                                    /* as the Dock: point samples, 8 bit steps around a block DC (mod_dv.c) */
            static int32_t dc = 0x5BE; static int8_t q8[2048]; int32_t sum = 0;
            for (int i = 0; i < m; i++) { int v = 0x5BE + (int)(in[2 * i] / 32768.0 * g * 1200); sum += v; int q = (v - dc) >> 4; q8[i] = (int8_t)(q > 127 ? 127 : q < -127 ? -127 : q); }
            dc += (sum / m - dc) / 4;
            dv_feed8(&d, q8, m, t);
        } else dv_feed(&d, out, m, t);
#if DV_AMBE
        if (vout) {                                                /* the ring as the DAC would read it (12 bit around 0x800) */
            uint32_t b = dva_buffered(d.ambe); static uint16_t t[4096];
            while (b) { int m = b > 4096 ? 4096 : (int)b; dva_fill(d.ambe, t, m); for (int i = 0; i < m && vn < 8000 * 600; i++) vbuf[vn++] = (int16_t)((t[i] - 0x800) * 16); b -= (uint32_t)m; }
        }
#endif
        cec_dv_ev_t e[DV_NEV]; int k = dv_events(&d, e, DV_NEV);
        for (int i = 0; i < k; i++)
            printf("%6u ms %-6s %-5s slot %u cc %u fl %02X op %02X src %u dst %u nac %03X from '%s' to '%s' via '%s' '%s' text '%s'\n",
                   e[i].ms, P[e[i].proto % 5], K[e[i].kind % 9], e[i].slot, e[i].cc, e[i].flags, e[i].op, e[i].src, e[i].dst, e[i].nac,
                   e[i].from, e[i].to, e[i].via1, e[i].via2, e[i].text);
    }
    if (vout) {                                                    /* a 16 bit 8 kHz mono WAV */
        FILE *o = fopen(vout, "wb"); uint32_t n = (uint32_t)vn * 2u, h[11] = { 0x46464952, 36 + n, 0x45564157, 0x20746D66, 16, 0x00010001, 8000, 16000, 0x00100002, 0x61746164, n };
        fwrite(h, 4, 11, o); fwrite(vbuf, 2, (size_t)vn, o); fclose(o);
        printf("voice: %ld samples (%.1f s) -> %s\n", vn, vn / 8000.0, vout);
    }
    cec_dv_state_t st; dv_state(&d, &st);
    printf("frames %u errors %u events %u rr %.3f n %u\n", st.frames, st.errors, st.events, d.rrn ? d.rrs / d.rrn : 0.0f, d.rrn);   /* rr: the mean DMR sync correlation */
    return 0;
}
