/* Sonic HD pages. Pure: they draw one whole frame into fb from these structs and know nothing about the radio.
   Reference pictures and layout: Design-A/pages.py. Text pointers may be 0 = nothing there. */
#ifndef PAGES_H
#define PAGES_H
#include "gfx.h"
#define C_BG  RGB(0x000000)
#define C_FG  RGB(0xF4F6F2)
#define C_OR  RGB(0xFF9A1F)
#define C_DIM RGB(0x8A969D)
#define C_OFF RGB(0x1A2023)
#define C_LINE RGB(0x2A3338)
#define C_PAN RGB(0x10171A)
#define C_CY  RGB(0x4FD0E6)
#define C_GR  RGB(0x59E07A)
#define C_RD  RGB(0xFF5A4A)
#define C_YE  RGB(0xF2D640)
#define NO_LEVEL (-200)                                /* dBm value meaning "not measured": shown as -- and an empty meter */
typedef struct { const char *tag; uint16_t c; const char *info[3]; uint16_t ic[3]; uint8_t battery,inv,charge,volume; /* volume 1..101 = knob percent + 1, 0 unavailable */ /* 1: charging, 2: sustained rise only */ } Head;   /* c: tag colour; battery 0..100, 255 = do not draw; inv: bit i: info[i] inverse, a box in its colour */
typedef struct { const char *l,*r; uint16_t lc,rc; } Pair;                                                    /* left and right text on one line */

void page_boot(const char *version);

/* a channel or a tuned frequency. open: frequency and tag green, name on a cyan strip (homerx); otherwise idle (home).
   panel.l != 0: the DMR line with talk group (dmr) instead of the level graph.
   trace: ring of 160 levels in dBm, newest just before trace_head, NO_LEVEL = nothing */
typedef struct { Head h; uint32_t hz; uint8_t open; const char *name,*right; int16_t dbm; Pair panel; const int16_t *trace; uint8_t trace_head; Pair foot; uint8_t inv; const char *tone; uint16_t af; uint8_t dec_status; } HomeView;       /* inv: panel.l inverse */
void page_home(const HomeView*);
typedef struct {const char *dest,*mode;} DualLabel;
void page_dual(const HomeView*,uint32_t,uint32_t,const uint8_t*,unsigned,const DualLabel*);
void page_replay(unsigned current,unsigned more,unsigned total,unsigned chain);
void page_arts_status(const char *pause,unsigned pixels);
void page_arts(unsigned mode,unsigned period,unsigned state,unsigned ms);

/* digits: 0..6 typed digits of MMM.kkk; the dot is always drawn, untyped places are the short bars of the mock-up, the next one orange */
typedef struct { Head h; const char *digits; Pair hint,panel,foot; } EntryView;                               /* hint: line under the digits, panel: the dark box */
void page_entry(const EntryView*);

/* a name being typed. cur: the cursor, 0..length; group: the letters of the key pressed last, `taken` is the place of the one that counts; empty: none is open. hint: two texts above the foot */
typedef struct { Head h; const char *s; uint8_t cur,taken; const char *group; Pair hint,foot; } TextView;
void page_text(const TextView*);
void page_write(const Head*,const char *to,const char *count,const char *hint,const char *text,const Pair *foot);      /* a message being typed: its end stays in sight */
void page_message(const Head*,const char *who,const char *when,const char *sub,const char *text,const Pair *foot);      /* a message: words are kept whole, large letters when it fits */

/* up to 6 rows. m: middle text (cyan) drawn at x=53 when present (found list); bar: 0..28 filled pixels at x=106, -1 none, bc its colour.
   first/total: for the scroll bar, drawn only when total > 6 */
typedef struct { const char *l,*m,*r; uint16_t lc,rc,bc; int8_t bar; } Row;
/* Window units are rows for moving lists, pages for paged views. */
void page_scroll(unsigned first,unsigned visible,unsigned total,unsigned height);
void page_list(const Head*,const Row*,int rows,int selected,int first,int total);                             /* selected: index in rows, -1 none */

typedef struct { Head h; uint32_t hz; const char *name,*right; int16_t dbm; int found; const char *last; Pair foot; } ScanView;                 /* scan */
void page_scan(const ScanView*);
typedef struct { Head h; uint32_t hz; const char *name,*right; int16_t dbm; const char *time,*next; Pair foot; const char *tone; uint8_t open; uint16_t af; uint8_t dec_status; } HitView;                       /* hit */
void page_hit(const HitView*);

/* level: 160 columns in dBm (NO_LEVEL = not swept yet). fall: rows*160 bytes, value = dBm+200, 0 = nothing; fall_top = index of the newest row, drawn at the top, older ones below, wrapping.
   threshold in dBm: red dotted line. cursor: column or -1 */
typedef struct { Head h; uint32_t hz; const char *name; int16_t dbm,threshold; const int16_t *level; const uint8_t *fall; uint8_t fall_rows,fall_top; int16_t cursor; Pair foot; } RangeView;
void page_range(const RangeView*);

void page_menu(const Head*,const char *const names[9],int selected);                                           /* nine populated tiles */
void page_value(const Head*,const char *value,int position,int count,const char *low,const char *high,const Pair *foot);                        /* value; count bars 2..16, 0..position lit */
typedef struct { Head h; const char *big,*pct; uint8_t percent; const Row *rows; int n; Pair foot; } InfoView;                                 /* up to 3 rows */
void page_info(const InfoView*);
typedef struct { Head h; uint32_t hz; const char *name,*right; int16_t level; const char *time,*limit; Pair foot; } TxView;                     /* level 0..38 lit bars */
void page_tx(const TxView*);
void page_battery(const Head*,const char *line);                                                              /* low */
/* drawn over a finished page: dark box with orange rules (lock) or, with alarm, the red box (block) */
void overlay(const char *title,const char *line,int alarm);
#endif
