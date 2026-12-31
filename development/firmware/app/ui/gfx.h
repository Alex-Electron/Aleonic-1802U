#ifndef GFX_H
#define GFX_H
#include <stdint.h>
#define W_ 160
#define H_ 128
typedef struct { uint32_t adv:11,w:5,h:6,up:6; int32_t x:4; } Glyph;                  /* adv in 1/64 px; up: rows above the baseline; adv 0: not in this set */
typedef struct { uint8_t first,count,kern; const Glyph *g; const uint8_t *bits; } Font; /* data format: tools/bake.py */
/* 47 px and 32 px digits . - ; 21 px 32..90; 16 px and 10.5 px 32..126; 46 px letters of SONIC HD. Drawn signs: XL < place of a digit, > cursor of the range page; T \x7f battery */
enum { XL_,L_,M_,N_,T_,BIG_ };
extern const Font fonts[];
extern const uint8_t kerning[];
extern uint16_t fb[W_*H_] __attribute__((aligned(4)));
#define RGB(h) (uint16_t)((((h)>>19)&31)<<11|(((h)>>10)&63)<<5|(((h)>>3)&31))
enum { LEFT,RIGHT,MID };
/* a place is packed into one word, every field 0..255: the calls are shorter than with separate arguments */
#define BOX(x,y,w,h) ((uint32_t)(x)<<24|(uint32_t)(y)<<16|(uint32_t)(w)<<8|(uint32_t)(h))
#define AT(font,align,x,y,max) ((uint32_t)((font)<<2|(align))<<24|(uint32_t)(x)<<16|(uint32_t)(y)<<8|(uint32_t)(max))
#define HALF 0x20000000u                              /* added to AT: x + 1/2 */
#define DOWN(n) ((uint32_t)(n)<<8)                    /* added to AT */
/* everything is clipped to the screen; a text of 0 is empty; characters a set does not have are skipped */
void rect(uint32_t box,uint16_t c);
int  text(uint32_t at,const char*,uint16_t);          /* AT: y is the baseline, x the left end, right end or middle; at most max px wide, cut at the end; returns the width */
int  put(int font,int x,int y,const char*,uint16_t,int end);   /* x, end, result in 1/64 px: draws the characters that end before end, returns where the next would start */
#define NOWHERE 250                                   /* as y: only measured */
int  width(int font,const char*);                     /* not over 255 */
char *dec(char *p,unsigned v,int digits);             /* at least so many digits; returns the end */
char *decimal(char *p,unsigned v,int digits,unsigned point);      /* the same with a dot after the digit worth point */
uint16_t mix(unsigned back,unsigned front,unsigned part);         /* part of front in 1/32 */
extern const uint16_t warm[];                          /* the six heat colours */
uint16_t ramp(const uint16_t *six,int k,int n);       /* the colour at k of n */
uint16_t heat(int16_t dbm);
uint16_t fall(int16_t dbm);                              /* waterfall colours */
#endif
