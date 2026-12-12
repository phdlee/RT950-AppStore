/* js8_dict.h - numbers <-> words of the JSC word list of JS8Call. The list is not in the program: it is the separate data file
   data/js8call.jsc (GPL-3.0, its own licence) that the user puts in disk0; it is read through rd in small pieces */
#ifndef JS8_DICT_H
#define JS8_DICT_H
#include <stdint.h>
#include <stdbool.h>

#define JS8_TXMAX 96                           /* longest text to send */
typedef bool (*js8_rd_t)(uint32_t off, void *buf, uint32_t n);
bool js8_dict_open(js8_rd_t rd);               /* false: no or a wrong file (calls, commands and grid squares still work) */
int  js8_dict_word(uint32_t idx, char *out);   /* out[32]; 0 = a rare word that is not in the radio */

/* a text to send: the longest word of the list at every position. The whole list is read once (about 0.3 s), in steps */
typedef struct { char t[JS8_TXMAX + 1]; uint8_t n; uint16_t blk; uint32_t m[JS8_TXMAX]; } js8_find_t;   /* m: number | length << 18 */
void js8_find_begin(js8_find_t *f, const char *text);
bool js8_find_step(js8_find_t *f, int blocks);                 /* true = done */
#endif
