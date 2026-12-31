/* Scan logic without any radio address: the caller tunes, measures and draws; this decides. Host-tested in test/scan_test.c.
   Facts behind the numbers: Research/scan-tune-txblock.md, "Signal detection and scan timing". */
#ifndef SCAN_H
#define SCAN_H
#include <stdint.h>
typedef struct {
    int16_t rssi; uint8_t open,ready;                          /* rssi: 0x7F = receiver restarted, nothing measured yet, else minus dBm; open: squelch, on a DMR channel: somebody speaks; ready: no retune in progress */
    uint8_t dmr,carrier,sync,empty; uint32_t blocks;           /* DMR channels only: any carrier, noise too; frames of a DMR station are being followed; no slot has anything for us; counter of received blocks of 2.5 ms */
    uint8_t css_kind,css_match;                               /* selected FM code, fresh qualified match */
    uint8_t voice;                                             /* voice bursts are coming in: the call has begun or is being joined */
    uint8_t call_seq; /* Low byte of qualified DMR starts, sampled with open. */
} Sense;
enum { SCAN_STALE_MS=250 };
enum { SCAN_OFF,SCAN_WAIT,SCAN_HOLD };                         /* WAIT: dwelling on an item; HOLD: stays on a signal */
enum { DO_NOTHING,DO_TUNE,DO_FOUND,DO_LEFT,DO_ABORT };         /* TUNE: tune to s->item, then call scan_tuned; FOUND: signal at s->item, now holding; LEFT: hold ended (the next call returns DO_TUNE); ABORT: receiver does not answer, scan is OFF */
typedef struct {
    /* set by the caller before scan_start */
    uint16_t count;                                            /* items 0..count-1 */
    uint8_t by_level;                                          /* 0: a signal is an open squelch. 1: level >= threshold (range sweep); squelch is ignored */
    uint8_t stop;                                              /* 0: note signals and go on (sweep), 1: hold on them */
    int16_t threshold;                                         /* dBm */
    uint16_t hang_ms,longest_ms;                               /* hold ends after this long without signal / at the latest, 0 = no limit */
    uint8_t mixed; /* 0 fixed, 1 Smart, 2 fast Smart. */
    uint8_t *skip;                                             /* one bit per item, 1 = never visit; may be 0 */
    /* results and state, read only for the caller */
    uint8_t state; uint16_t item; int16_t dbm;                 /* dbm: level of the last finished item, -200 = none */
    uint16_t passes; uint32_t looks,held_since,quiet_since;
    uint32_t t0,opened; uint8_t seen,retried,fails,want,fresh,quiet; int8_t dir;
    uint32_t b0,blocks,moved,carried,synced,late; uint8_t busy,heard; int16_t floor;      /* DMR: block numbers; busy: since `late` the radio has refused to tune for now; heard: the item just visited has a DMR station on air; floor: level of DMR channels without one, NONE = not known yet */
} Scan;
void scan_start(Scan*,uint16_t first,uint32_t now);             /* now: milliseconds, wraps */
void scan_tuned(Scan*,uint32_t now,int ok);                     /* right after the caller's tune call returned; ok 0 = it could not tune, -1 = not at this moment: try again */
int  scan_step(Scan*,const Sense*,uint32_t now);                /* call every 5..20 ms */
void scan_next(Scan*,int dir);                                  /* the user wants the next (1) or previous (-1) item now, also out of a hold */
void scan_look(Scan*,int hit,int dbm);                          /* for a caller that has looked at s->item in its own way, in SCAN_WAIT: 0 = nothing here, on to the next item without tuning; 1 = visit it, the next scan_step returns DO_TUNE */
void scan_stop(Scan*);
/* Before scan_step, only for passive observers. No change to scan timing. */
int scan_observable(const Scan*,const Sense*);
#endif
