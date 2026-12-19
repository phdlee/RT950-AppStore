/* dv_ambe.h - DV Scanner's D-STAR AMBE decoder (dv_ambe.c, mbelib ISC). The app has no libm: the float functions are the Dock's
   (mathf, cec/math.h), fabsf the FPU's own instruction. */
#ifndef DV_AMBE_H
#define DV_AMBE_H
#include <stdint.h>
#include <stdbool.h>

#define DV_AMBE 1
#define DV_VOICE_DEFER 1          /* capture during the call, play after it (no receiver noise mixed in) */
#define DVA_BYTES 7800u           /* dva_t: 250-frame capture (5 s) + the 100 ms play ring + the codec state */

#ifdef DVA_IMPL                   /* dv_ambe.c only: the prototypes first, then the names are the Dock's functions */
#include <math.h>
#include "cec_sdk.h"
#define sinf(x)   mathf->sinf(x)
#define cosf(x)   mathf->cosf(x)
#define sqrtf(x)  mathf->sqrtf(x)
#define expf(x)   mathf->expf(x)
#define logf(x)   mathf->logf(x)
#define powf(a,b) mathf->powf(a, b)
#define floorf(x) mathf->floorf(x)
#define fabsf(x)  __builtin_fabsf(x)
#endif

void dva_init(void *m);
void dva_bit(void *m, int i, int bit);                   /* voice bit i (0..71) of a frame */
int  dva_frame(void *m);                                 /* the frame in: stored while capturing (else decoded into the ring) */
bool dva_ready(const void *m);                           /* enough buffered to start the DAC */
uint32_t dva_buffered(const void *m);
int  dva_fill(void *m, uint16_t *dst, int n);            /* the DAC's source (interrupt) */
void dva_stats(const void *m, uint32_t *frames, uint32_t *errs);
void dva_cap_begin(void *m);                             /* call start: store frames, do not feed the DAC ring */
void dva_play_arm(void *m);                              /* call end: resynthesize the captured frames into the ring */
void dva_play_pump(void *m);                             /* keep the ring fed while playing (2 frames a call) */
void dva_play_done(void *m);                             /* playback finished (or cancelled) */
bool dva_play_pending(const void *m);                    /* armed and has frames to play / still feeding */
uint32_t dva_cap_count(const void *m);                   /* frames captured in the last call */
#endif
