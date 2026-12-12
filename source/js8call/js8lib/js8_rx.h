/* js8_rx.h - JS8 receive engine (GPL-3.0). Streaming: no slot clock is needed to receive.
 *
 * Audio int16 9600 Hz -> 6000 Hz -> every quarter symbol two FFTs (the tones' bins and the half bins between them) -> a short ring of
 * the last 7 symbols finds a sync block of a frame anywhere in time and frequency -> every hit becomes a channel that
 * collects only its own soft bits (174 bytes) while the frame comes in -> LDPC + CRC as soon as the last data symbol is there.
 * A frame whose start was lost (a late start, our own transmission, fading) is found by its middle sync block; its first half is
 * then taken from a coarse history (one row a symbol).
 * So there is no big waterfall memory (FT8 engine: 30 KB), twice the time / frequency resolution of the Dock's FT8 engine, no
 * decode gap between the slots and no need for a clock: the frames' own start times give the slot clock (js8rx_t.phase).
 *
 * Slow (320 ms symbols, 30 s frames) needs twice the FFT memory and is left out.
 */
#ifndef JS8_RX_H
#define JS8_RX_H
#include "js8_code.h"

#define JS8_FS      6000
#define JS8_NSYM    960                        /* samples of the longest symbol */
#define JS8_FLO     400                        /* Hz: the lowest tone 0 */
#define JS8_FHI     2640                       /* Hz: the highest tone 7 */
#define JS8_NBIN    718                        /* half bins of the range at 3.125 Hz */
#define JS8_OSR     4                          /* steps per symbol */
#ifndef JS8_RSTEP
#define JS8_RSTEP   2                          /* the sync ring keeps every n-th step */
#endif
#define JS8_ROWS    (6 * JS8_OSR / JS8_RSTEP + 2)
#define JS8_HIST    44                         /* symbols of coarse history: the first half of a frame found by its middle sync block */
#define JS8_GRP     16                         /* half bins per noise group */
#ifndef JS8_NCH
#define JS8_NCH     36                         /* channels: frames followed at the same time */
#endif

typedef struct {
    uint8_t  llr[87];                          /* 174 soft bits, 4 bits each */
    uint16_t bin;                              /* tone 0, half bins from JS8_FLO */
    uint32_t t0;                               /* step number of the frame's first symbol */
    uint16_t score;                            /* sync: the first block, + the second one later */
    uint8_t  st;                               /* 0 free, 1 collecting, 2 ready to decode */
    int16_t  score2;                           /* 8 x the second block */
    uint8_t  side;                             /* sync sum one ring row earlier, 0xFF = the start is refined */
    uint8_t  focus, mid;                       /* mid: found by the middle sync block */
    float    sig;                              /* sum of the strongest tone's power / noise of the data symbols */
} js8_ch_t;

typedef struct {
    js8_frame_t f;
    uint16_t hz;                               /* audio frequency of tone 0 */
    int8_t   snr;                              /* dB in 2500 Hz */
    uint8_t  nerr;                             /* corrected bits */
    uint32_t t0_ms;                            /* start of the frame, stream time (js8rx_ms) */
} js8_rx_frame_t;

typedef struct {
    union { float f[2 * JS8_NSYM / 2]; float work[JS8_LDPC_WORK]; } w;    /* FFT in place / LDPC */
    int16_t  x[JS8_NSYM];                      /* the last symbol of audio, ring */
    uint8_t  ring[JS8_ROWS][(JS8_NBIN + 1) / 2];   /* 4 bit amplitudes / noise */
    uint8_t  hist[JS8_HIST][(JS8_NBIN / 2 + 1) / 2];   /* one row a symbol, whole bins, 4 bit */
    float    noise[JS8_NBIN / JS8_GRP + 1];
    js8_ch_t ch[JS8_NCH];
    int16_t  dl[16];                           /* resampler delay line */
    uint8_t  dlp, ph, mode, warm, cold;
    uint16_t sym, hop, nbin, xp, fill;         /* samples per symbol / step, half bins in use */
    uint16_t focus_bin;                        /* 0 = none */
    uint32_t step, hstart;                     /* steps done; the history is valid from here */
    uint32_t seen_h[12]; uint32_t seen_t[12]; uint8_t seen_p;       /* frames already given out */
    uint16_t thr;
    /* a slot window for new frames (0 = any time): phase = stream time of a slot start, ms */
    int32_t  phase; uint8_t gated;
    uint32_t n_cand, n_try, n_ok;              /* counters */
} js8rx_t;

void js8rx_begin(js8rx_t *r, int mode);
void js8rx_focus(js8rx_t *r, int hz);          /* the partner's audio frequency: its frames come first (0 = none) */
void js8rx_gate(js8rx_t *r, bool on, int32_t phase_ms);   /* frames start only near the slot starts (a known clock) */
/* n samples of 9600 Hz audio: at most one step (js8rx_hop_in input samples); returns the samples used */
int  js8rx_push(js8rx_t *r, const int16_t *in, int n);
void js8rx_skip(js8rx_t *r, int n);            /* n input samples were lost: keep the time */
void js8rx_jump(js8rx_t *r, uint32_t n);        /* n input samples went by without receiving (our own transmission): frames under way are dropped */
bool js8rx_decode(js8rx_t *r, js8_rx_frame_t *out, bool *got);   /* one ready channel; false = nothing to do */
uint32_t js8rx_ms(const js8rx_t *r);           /* stream time */
int  js8rx_hz(const js8rx_t *r, int bin);
int  js8rx_active(const js8rx_t *r);           /* channels in use */
/* a display row: w columns (0..15) of the last step, lo..hi Hz */
void js8rx_row(const js8rx_t *r, uint8_t *out, int w, int lo, int hi);

#endif
