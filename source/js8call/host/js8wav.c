/* js8wav.c - PC: a band full of JS8 stations as a WAV file (12 kHz), to test a receiver with.
   js8wav scene.txt out.wav length_s [noise 0..8000]      scene lines: start_s speed hz snr my_call to|- text   (# = comment)
   Uses the app's own message and code makers; js8ref.py and the recordings check those against JS8Call. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../js8lib/js8_rx.h"
#include "../js8lib/js8_msg.h"
#define FS 12000
static FILE *fd;
static bool rd(uint32_t o, void *b, uint32_t n) { return !fseek(fd, (long)o, SEEK_SET) && fread(b, 1, n, fd) == n; }
static double gauss(void) { double u = (rand() + 1.0) / (RAND_MAX + 2.0), v = rand() / (RAND_MAX + 1.0); return sqrt(-2 * log(u)) * cos(6.283185307 * v); }
static void u32(FILE *f, uint32_t v) { fwrite(&v, 4, 1, f); }
int main(int c, char **v)
{
    if (c < 4) { puts("js8wav scene.txt out.wav seconds [noise]"); return 1; }
    int n = atoi(v[3]) * FS; double sg = c > 4 ? atof(v[4]) : 600; static char l[400]; static js8_build_t B;
    float *x = calloc((size_t)n, sizeof *x); FILE *f = fopen(v[1], "r");
    fd = fopen("data/js8call.jsc", "rb"); if (!fd || !f || !js8_dict_open(rd)) { puts("files?"); return 1; }
    srand(7);
    while (fgets(l, sizeof l, f)) {
        double t0; int sp, hz, snr, k = 0; char my[16], to[16];
        if (l[0] == '#' || sscanf(l, "%lf %d %d %d %15s %15s %n", &t0, &sp, &hz, &snr, my, to, &k) < 6) continue;
        char *t = l + k; t[strcspn(t, "\r\n")] = 0; js8_clean(t);
        if (!js8_build_begin(&B, my, "", strcmp(to, "-") ? to : "", t, sp)) { printf("refused: %s\n", t); return 1; }
        while (!js8_build_step(&B, 50)) { }
        const js8_mode_t *m = &JS8_MODE[sp]; int sy = m->sym_ms * FS / 1000; double am = sg * sqrt(2 * pow(10, snr / 10.0) * 2500 / (FS / 2.0)), ph = 0;
        for (int i = 0; i < B.n; i++) {
            uint8_t s[79]; js8_encode(&B.f[i], sp, s); int a = (int)((t0 + (i * m->slot_ms + m->delay_ms) / 1000.0) * FS);
            for (int j = 0; j < 79 * sy; j++) { ph += 6.283185307 * (hz + s[j / sy] * m->hz100 / 100.0) / FS; if (a + j >= 0 && a + j < n) x[a + j] += (float)(am * sin(ph)); }
        }
        printf("%6.1f s %4d Hz %3d dB %s > %s: %s (%d frames)\n", t0, hz, snr, my, to, t, B.n);
    }
    FILE *o = fopen(v[2], "wb"); fwrite("RIFF", 4, 1, o); u32(o, 36u + (uint32_t)n * 2u); fwrite("WAVEfmt ", 8, 1, o); u32(o, 16); u32(o, 1 | 1u << 16); u32(o, FS); u32(o, FS * 2); u32(o, 2 | 16u << 16); fwrite("data", 4, 1, o); u32(o, (uint32_t)n * 2u);
    for (int i = 0; i < n; i++) { double y = x[i] + sg * gauss(); int16_t q = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y); fwrite(&q, 2, 1, o); }
    fclose(o); return 0;
}
