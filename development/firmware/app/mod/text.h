/* A name typed with the ten digits as on a telephone, page TEXT of BUILD-PLAN P11. Pure: no screen, no clock but the milliseconds passed in. */
#ifndef TEXT_H
#define TEXT_H
#include <stdint.h>
#define TEXT_MAX  16
#define TEXT_WAIT 1000u                                  /* ms after which the same digit starts a new character */
enum { TK_0, TK_STAR=10, TK_HASH, TK_UP, TK_DOWN, TK_EXIT, TK_EXIT_HELD, TK_MENU };       /* digits are 0..9; the knob gives TK_UP and TK_DOWN */
enum { TEXT_MORE, TEXT_DONE, TEXT_LEAVE };
enum { SET_UPPER, SET_LOWER, SET_DIGITS };
typedef struct {
    char s[TEXT_MAX+1];
    uint8_t len,cur,set,key,tap,max;                     /* cur: the cursor, 0..len; key: digit whose letters are still open, 0 none; tap: which of them; max: most characters of this field */
    uint32_t at;
} Text;
void text_start(Text *t,const char *s,unsigned max);     /* cursor at the end; max: ED_NAME, ED_CNAME or ED_RNAME of edit.h, never more than TEXT_MAX */
int  text_key(Text *t,unsigned key,uint32_t now);        /* TEXT_DONE (MENU; spaces at the end are cut) or TEXT_LEAVE (EXIT held) */
int  text_tick(Text *t,uint32_t now);                    /* 1: the open letter has just been taken, draw again */
const char *text_group(const Text *t,unsigned *taken);   /* for the lower line: "ABC2" and the place of the letter, "" when none is open */
#endif
