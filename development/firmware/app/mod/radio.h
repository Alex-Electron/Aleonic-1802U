/* Everything that touches the receiver and the transmitter. Main task only. */
#ifndef RADIO_H
#define RADIO_H
#include "night.h"
typedef struct { u32 to,from; u8 kind,mode; } PairCall;
void radio_pair_id(PairCall *call,u8 seq);
#include "scan.h"
/* Stored channels are always RX only. Manual bench is separate. */
#define TX_EVER 0
extern volatile u8 bench;
int bench_start(u32 rx,u32 tx,u32 power,u32 apc);
extern u32 bench_tone;                                 /* the word at +0x20 of the channel record: the tone that is sent; 0 none. Used up by bench_start */
int ptt_down(void);
extern u8 ptt_all;                                      /* PTT on every frequency, not only in the bands of may_send */
int may_send(u32 hz);
void radio_night(int on);                              /* 1: the old screens are in front. PTT works there by the same rule of frequencies */
void bench_cancel(void);
int bench_dmr_ptt(void);
extern u16 tx_contact;
#define SPARE 1023u                                    /* a channel record in RAM nobody uses: free frequencies and all receive-only channels go through it */
#define RX_LOW  60000000u                              /* experimental tuning bounds, not a hardware rating */
#define RX_HIGH 960000000u
#define DMR_LOW  RX_LOW                            /* same VFO limits as FM */
#define DMR_HIGH RX_HIGH
enum { TX_FAULT,TX_BLOCKED,TX_FREE };                  /* FAULT: the block could not be set or verified */
extern u8 tx_state;
extern u8 radio_why;                                   /* why the last tuning failed, see WHY_ below; for the report */
enum { WHY_OK,WHY_BLOCK,WHY_TRIM,WHY_BUSY,WHY_SCREEN,WHY_ANSWERS,WHY_TIMEOUT,WHY_OTHER_HZ,WHY_INPUT };
extern u8 squelch;                                     /* 0 open .. 9 tight, 255 = as Night has it */
int  squelch_open(void);                               /* no squelch at all: every channel looks busy */
int  radio_lift(int on);                               /* 1: squelch open until 0 or the next tuning, the setting stays; -1: just ask. Returns whether it is */
void radio_init(void);
void radio_watch(void);                                /* every pass of the main loop */
int  radio_idle(void);                                 /* no transmission in any stage: retuning is harmless */
int  radio_transmitting(void);
int  tx_allowed(u32 ch);                               /* may this stored channel transmit from Sonic HD? */
int  radio_channel(u32 ch);                            /* 0 = refused or failed */
int  radio_tune(u32 hz,int wide,const char *name);     /* receive only */
int radio_direct_rx(u32 hz);
int  radio_tune_am(u32 hz,int wide,int am,const char *name);
int  radio_record(u32 record,const char *name);        /* receive only: a record laid out like a stored channel, FM or DMR, wherever it lies. The same frequency in both directions means a direct DMR channel, any other a repeater */
int  radio_handover(u32 ch);                           /* the stored record itself, for Night's screen; the block stays on */
void radio_sense(Sense*);
u32  rec_hz(u32 ch);
int  rec_type(u32 ch);                                 /* 0 = empty or unusable */
#endif
