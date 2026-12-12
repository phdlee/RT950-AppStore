/* js8_code.h - the JS8 channel code: CRC-12, LDPC (174,87), Costas arrays, tones (GPL-3.0, see ../LICENSE)
   A frame = 72 payload bits + 3 type bits + CRC-12 = 87 bits -> 174 bits -> 58 tones of 3 bits + 21 sync tones = 79 tones. */
#ifndef JS8_CODE_H
#define JS8_CODE_H
#include <stdint.h>
#include <stdbool.h>

enum { JS8_NORMAL = 0, JS8_FAST = 1, JS8_TURBO = 2, JS8_NMODE = 3 };    /* Slow (30 s) is not supported: js8_rx.h */
enum { JS8_T_FIRST = 1, JS8_T_LAST = 2, JS8_T_DATA = 4 };               /* the 3 type bits */

typedef struct { uint8_t b[9]; uint8_t type; } js8_frame_t;             /* 72 bits, MSB first */

typedef struct { uint16_t sym_ms, slot_ms, delay_ms; uint16_t hz100; } js8_mode_t;   /* symbol, slot, start delay, tone spacing x 100 */
extern const js8_mode_t JS8_MODE[JS8_NMODE];

const uint8_t *js8_costas(int mode, int block);                         /* 7 tones of sync block 0..2 */
void js8_encode(const js8_frame_t *f, int mode, uint8_t tones[79]);

#define JS8_LDPC_WORK (522 + 174)                                       /* floats */
/* soft bits (174, > 0 = 1, any scale) -> frame. work: JS8_LDPC_WORK floats. Returns the corrected bits (0..), -1 = no decode */
int js8_decode(const int8_t *llr, js8_frame_t *out, float *work, int max_iter);

#endif
