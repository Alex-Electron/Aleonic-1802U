/* Measuring over the programming cable, 9600 baud, driven by tools/lab.py. Not needed for normal use. */
#ifndef LAB_H
#define LAB_H
#include "night.h"
#define LAB_WORDS 4080
#define LAB_LOG 3120                                   /* so many words a log may take: behind them lie the waterfall and the notes of the channel scan */
extern u32 lab_mem[LAB_WORDS];
void lab_skip(void);                                   /* what has come in belongs to somebody else */
void lab_poll(void);                                   /* every pass of the main loop */
int  lab_busy(void);                                   /* a log runs: keep the passes short */
void cable(const char*);                               /* main.c */
void flush(void);                                      /* waits until all of it is out, half a second at most */
char *hex(char*,u32);
#endif
