/* js8sim.c - PC test: frames of random content, frequency and start time in white noise -> the decode rate.
   js8sim mode snr_from snr_to frames [late ms] [gated] [focus] */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include "../js8lib/js8_rx.h"
static js8rx_t R;
static double gauss(void) { double u = (rand() + 1.0) / (RAND_MAX + 2.0), v = rand() / (RAND_MAX + 1.0); return sqrt(-2 * log(u)) * cos(6.283185307 * v); }
static double uni(void) { return rand() / (RAND_MAX + 1.0); }
int main(int c, char **v)
{
    int mode = atoi(v[1]), a = atoi(v[2]), b = atoi(v[3]), N = atoi(v[4]), late = c > 5 ? atoi(v[5]) : 0, gate = c > 6 ? atoi(v[6]) : 0, foc = c > 7 ? atoi(v[7]) : 0;
    int n = JS8_MODE[mode].slot_ms * 96 / 10, sy = JS8_MODE[mode].sym_ms * 96 / 10;
    static int16_t x[160000];
    for (int s = a; s >= b; s--) {
        srand(1234); js8rx_begin(&R, mode);
        if (gate) js8rx_gate(&R, true, 0);
        int ok = 0, bad = 0; double es = 0, ms = 0;
        for (int f = 0; f < N; f++) {
            js8_frame_t m; for (int i = 0; i < 9; i++) m.b[i] = (uint8_t)(uni() * 256); m.type = (uint8_t)(uni() * 8);
            uint8_t t[79]; js8_encode(&m, mode, t);
            double fr = 500 + uni() * 1900, dt = JS8_MODE[mode].delay_ms / 1000.0 - 0.3 + uni() * 0.8, ph = 0, sg = 600, am = sg * sqrt(2 * pow(10, s / 10.0) * 2500 / 4800.0);
            if (getenv("ALIGN")) { fr = (int)(fr / 6.25) * 6.25; dt = (int)(dt / 0.16) * 0.16 + 0.00066; }
            int s0 = (int)(dt * 9600);
            if (foc) js8rx_focus(&R, (int)fr);
            for (int i = 0; i < n; i++) {
                double y = sg * gauss(); int k = i - s0;
                if (k >= 0 && k < 79 * sy) { ph += 6.283185307 * (fr + t[k / sy] * JS8_MODE[mode].hz100 / 100.0) / 9600; if (k >= late * 96 / 10) y += am * sin(ph); }
                x[i] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
            }
            bool hit = false;
            for (int i = 0; i < n;) {
                i += js8rx_push(&R, x + i, n - i > 384 ? 384 : n - i);
                js8_rx_frame_t o; bool g;
                while (js8rx_decode(&R, &o, &g)) if (g) {
                    if (!memcmp(o.f.b, m.b, 9) && o.f.type == m.type) { if (!hit) { hit = true; es += o.snr - s; ms += (double)o.t0_ms - (f * (double)JS8_MODE[mode].slot_ms + dt * 1000); } } else bad++;
                }
            }
            ok += hit;
        }
        printf("snr %d: %d/%d  false %d  snr err %.1f dB  time err %.0f ms  cand/slot %.1f try/slot %.1f\n", s, ok, N, bad, ok ? es / ok : 0, ok ? ms / ok : 0, (double)R.n_cand / N, (double)R.n_try / N);
    }
    return 0;
}
