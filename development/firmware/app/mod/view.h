/* The arithmetic of the spectrum page: columns, peaks that fall slowly, a scale that follows, jumps to signals, a window that moves. No radio address here: the caller
   tunes and measures. Host-tested in test/view_test.c. Levels in 0.1 dBm, as fast_level gives them */
#ifndef VIEW_H
#define VIEW_H
#include <stdint.h>
#define VIEW_COLS 160
#define VIEW_SPANS 6                                   /* 0.4, 0.8, 1.6, 4, 8, 0.2 MHz */
#define VIEW_NONE (-2000)                              /* not measured */
#define VIEW_LOW 60000000u                             /* the receiving range: the window stops at its ends */
#define VIEW_HIGH 960000000u
#define VIEW_THRESHOLDS 14                             /* AUTO, AUTO +3 +6 +10 +15 dB, then -110..-70 dBm */
typedef struct {
    uint32_t left,step;                                /* frequency of column 0, Hz per column */
    int16_t level[VIEW_COLS],peak[VIEW_COLS];
    int16_t floor,top;                                 /* noise, upper end of the graph */
    uint16_t age;                                      /* ms not yet taken from the peaks */
    uint8_t span,parts;                                /* parts: tunings for each column, their spacing is step/parts */
    uint8_t best[VIEW_COLS];                           /* the tuning that gave the level; a later one only when it is 3 dB stronger */
} View;
void view_window(View*,uint32_t centre,unsigned span);  /* centre in column 80 unless an end of the receiving range is nearer; everything measured is forgotten */
int  view_move(View*,int dir);                          /* by half the width, what stays in the window is kept. 0: already at the end */
int  view_col(const View*,uint32_t hz);                 /* -1: not in the window */
uint32_t view_hz(const View*,int col);                  /* of the tuning that gave the level */
uint32_t view_tuning(const View*,unsigned i);           /* i < VIEW_COLS*parts */
void view_put(View*,unsigned i,int level,int hold);              /* the level of tuning i: a column shows the strongest of its tunings */
void view_age(View*,uint32_t ms);                       /* peaks fall by 10 dB a second */
void view_scale(View*);                                 /* after a pass: noise, upper end (at most 6 dB per call, at least 30 dB above the noise) */
int  view_height(const View*,int level,int height);     /* 0..height */
int  view_threshold(const View*,unsigned sel);
int  view_next(const View*,int col,int dir,int above);  /* middle of the next signal over `above` to the right (dir>0) or left, round the end; -1: none */
int  view_strongest(const View*);                       /* -1: nothing measured */
#endif
