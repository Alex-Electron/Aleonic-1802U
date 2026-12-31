/* A message typed with the ten digits, Latin and Cyrillic. Pure: no screen, no radio, only the milliseconds passed in. Letters are those of our fonts: 32..126, 128..159 capitals, 160..191 small, 192/193 the letter Yo */
#ifndef WRITE_H
#define WRITE_H
#include <stdint.h>
enum { WRITE_MAX=120, WRITE_WAIT=1000 };
enum { WR_UPPER, WR_LOWER, WR_RUS, WR_RUS_LOWER, WR_DIGITS, WR_SETS };
typedef struct { char s[WRITE_MAX+1]; uint8_t len,set,key,tap; uint32_t at; } Write;       /* key: 1 + the digit whose letters are still open, 0 none */
void write_start(Write *w);
void write_digit(Write *w,unsigned digit,uint32_t now);  /* 0..9 */
void write_set(Write *w);                                /* the next kind of letters */
int  write_back(Write *w);                               /* takes the last letter away; 0: there was none */
int  write_tick(Write *w,uint32_t now);                  /* 1: the open letter has just been taken, draw again */
const char *write_group(const Write *w,unsigned *taken); /* the letters of the open digit */
int  write_plain(const Write *w,uint16_t *out);          /* as 16 bit letters for the air; blanks at the end are left out */
#endif
