/* js8dec.c - PC test: raw int16 9600 Hz on stdin -> the decoded frames. js8dec [mode] [focus Hz] [slot phase ms | -1] */
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include "../js8lib/js8_rx.h"
static js8rx_t R;
int main(int c, char **v)
{
#ifdef _WIN32
    _setmode(0, _O_BINARY);
#endif
    js8rx_begin(&R, c > 1 ? atoi(v[1]) : 0);
    if (c > 2) js8rx_focus(&R, atoi(v[2]));
    if (c > 3 && atoi(v[3]) >= 0) js8rx_gate(&R, true, atoi(v[3]));
    int16_t b[384]; size_t n; int mx = 0;
    while ((n = fread(b, 2, 384, stdin)) > 0) {
        for (size_t i = 0; i < n;) i += (size_t)js8rx_push(&R, b + i, (int)(n - i));
        js8_rx_frame_t f; bool g; int a = js8rx_active(&R); if (a > mx) mx = a;
        while (js8rx_decode(&R, &f, &g)) if (g) {
            printf("F %u %d %d ", f.t0_ms, f.hz, f.snr);
            for (int i = 0; i < 9; i++) printf("%02x", f.f.b[i]);
            printf(" %d %d\n", f.f.type, f.nerr);
        }
    }
    printf("S cand %u try %u ok %u max %d size %u\n", R.n_cand, R.n_try, R.n_ok, mx, (unsigned)sizeof R);
    return 0;
}
