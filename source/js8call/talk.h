/* talk.h - the messages on the band: frames -> messages, stations heard (GPL-3.0). No radio or screen code: tested on the PC too */
#ifndef TALK_H
#define TALK_H
#include "js8lib/js8_msg.h"

#define T_MSGS 14
#define T_TXT  108
#define T_STNS 20
enum { F_MINE = 1, F_OPEN = 2, F_TOME = 4, F_BAD = 8, F_PART = 16, F_SUM = 32, F_NEW = 64, F_WAIT = 128 };
/* OPEN: more frames to come; TOME: for my call; BAD / SUM: the checksum is wrong / right; PART: the start is missing;
   NEW: not looked at yet; WAIT: mine, not sent yet */
typedef struct {
    char     from[12], to[12], text[T_TXT];
    uint32_t ms;                               /* when its last frame began, dk->millis() */
    uint16_t hz, tod;                          /* audio; UTC minutes of the day, 0xFFFF = not known */
    int8_t   snr, cmd;
    uint8_t  fl, nfr, cut;                     /* frames; cut: where the free text begins in text */
} tmsg_t;
typedef struct { char call[12], grid[4]; uint32_t ms; uint16_t hz; int8_t snr, rep; uint8_t n, pad; } tstn_t;    /* rep: how the station reads me, JS8_NONUM = not known */

extern char t_my[12];                          /* my call */
void    talk_clear(void);
int     talk_count(void);
tmsg_t *talk_msg(int i);                       /* 0 = the newest */
tmsg_t *talk_add(void);                        /* a new one (the oldest goes) */
/* a decoded frame; returns its message. *done: the message is complete */
tmsg_t *talk_frame(const js8_frame_t *f, uint16_t hz, int8_t snr, uint32_t ms, uint16_t tod, uint32_t slot_ms, uint16_t tol_hz, bool *done);
void    talk_tick(uint32_t now, uint32_t slot_ms);      /* close messages whose next frame never came */
int     stn_count(void);
tstn_t *stn_get(int i);                        /* 0 = the last heard */
tstn_t *stn_find(const char *call);
#endif
