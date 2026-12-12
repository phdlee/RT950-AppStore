/* js8_msg.h - JS8 messages: frames <-> calls, commands, text (GPL-3.0; the formats are those of JS8Call's Varicode.cpp) */
#ifndef JS8_MSG_H
#define JS8_MSG_H
#include "js8_code.h"
#include "js8_dict.h"

enum { JS8_K_NONE, JS8_K_HB, JS8_K_CQ, JS8_K_CALL, JS8_K_CDIR, JS8_K_DIR, JS8_K_DATA };
/* commands (JS8Call's numbers) */
enum { JS8_C_SNRQ = 0, JS8_C_DIT, JS8_C_NACK, JS8_C_HEARQ, JS8_C_GRIDQ, JS8_C_RELAY, JS8_C_STATUSQ, JS8_C_STATUS, JS8_C_HEARING, JS8_C_MSG, JS8_C_MSGTO,
       JS8_C_QUERY, JS8_C_QMSGS, JS8_C_QCALL, JS8_C_ACK, JS8_C_GRID, JS8_C_INFOQ, JS8_C_INFO, JS8_C_FB, JS8_C_HWCPY, JS8_C_SK, JS8_C_RR, JS8_C_QSLQ, JS8_C_QSL,
       JS8_C_CMD, JS8_C_SNR, JS8_C_NO, JS8_C_YES, JS8_C_73, JS8_C_HBSNR, JS8_C_AGNQ, JS8_C_TEXT };
#define JS8_NONUM   (-99)
#define JS8_DTXT    88                         /* longest text of one data frame + 1 */

typedef struct {
    uint8_t kind, cq;                          /* JS8_K_*; cq: js8_cq_text() */
    char    from[13], to[13];                  /* "" = not in this frame; "<....>" = a compound call, sent in the frame before */
    int8_t  cmd, num;                          /* -1 = none; JS8_NONUM */
    char    grid[5];
    char    text[JS8_DTXT];                    /* data frames */
} js8_msg_t;

void js8_unpack(const js8_frame_t *f, js8_msg_t *m);
const char *js8_cmd_text(int cmd);             /* "SNR?", "73", ...; "" for free text */
const char *js8_cq_text(int cq);               /* "CQ CQ CQ", "CQ DX", ... */
bool js8_cmd_checked(int cmd);                 /* the text ends with a checksum */
/* text with a checksum at its end (" ABC"): true = right, then it is cut off */
bool js8_checksum(char *text);
bool js8_valid_call(const char *c);            /* a call or @GROUP that can be addressed */
int  js8_clean(char *t);                       /* to upper case, signs that cannot be sent -> space, single spaces; the length */

/* build: begin, step until it says done (reads the word list: about 0.3 s in all), then frames f[0..n-1] */
#define JS8_MAXF 20
typedef struct { js8_frame_t f[JS8_MAXF]; uint8_t n, done, mode; js8_find_t find; } js8_build_t;
/* to: the selected call or ""; text starts with a command ("SNR?", "MSG ...", "73"), is free text, "CQ CQ CQ PM36" or "HB PM36".
   false: cannot be sent (no or a wrong own call, ...) */
bool js8_build_begin(js8_build_t *b, const char *mycall, const char *mygrid, const char *to, const char *text, int mode);
bool js8_build_step(js8_build_t *b, int blocks);               /* true = done; b->n = 0: too long or not possible */

#endif
