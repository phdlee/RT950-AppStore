/* js8msg.c - PC test of js8_msg / js8_dict: lines on stdin
   E<tab>mode<tab>mycall<tab>grid<tab>to<tab>text   -> frames "hex:type ..."
   D<tab>hex<tab>type                               -> kind from to cmd num grid text */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../js8lib/js8_msg.h"
static FILE *fd;
static bool rd(uint32_t o, void *b, uint32_t n) { return !fseek(fd, (long)o, SEEK_SET) && fread(b, 1, n, fd) == n; }
int main(int c, char **v)
{
    static js8_build_t B; static char l[2000];
    if (c < 2 || !(fd = fopen(v[1], "rb")) || !js8_dict_open(rd)) { puts("no dictionary"); return 1; }
    while (fgets(l, sizeof l, stdin)) {
        l[strcspn(l, "\r\n")] = 0;
        char *p[6] = { l }; int n = 1;
        for (char *q = l; *q && n < 6; q++) if (*q == '\t') { *q = 0; p[n++] = q + 1; }
        if (l[0] == 'E') {
            js8_clean(p[5]);
            if (!js8_build_begin(&B, p[2], p[3], p[4], p[5], atoi(p[1]))) { puts("-"); continue; }
            while (!js8_build_step(&B, 8)) ;
            for (int i = 0; i < B.n; i++) { for (int k = 0; k < 9; k++) printf("%02x", B.f[i].b[k]); printf(":%d ", B.f[i].type); }
            puts("");
        } else {
            js8_frame_t f; js8_msg_t m; for (int k = 0; k < 9; k++) { unsigned x; sscanf(p[1] + 2 * k, "%2x", &x); f.b[k] = (uint8_t)x; } f.type = (uint8_t)atoi(p[2]);
            js8_unpack(&f, &m);
            printf("%d\t%s\t%s\t%d\t%d\t%s\t%s\t%d\n", m.kind, m.from, m.to, m.cmd, m.num, m.grid, m.text, m.cq);
        }
    }
    return 0;
}
