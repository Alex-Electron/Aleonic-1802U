/* DMR reception: one channel per frequency, every slot, call and colour code. Main task only, except the filter itself (interrupt). */
#ifndef DMR_H
#define DMR_H
#include "slots.h"
enum { RX_ALL,RX_SLOT,RX_OWN };                                /* everything; only the slot of the channel, every call and colour code; slot, groups and colour code of the channel */
int dmr_fer(void);
uint16_t dmr_meter(void);
uint16_t fm_meter(void);
extern uint8_t dmr_level,fm_level,fm_nr;
extern uint8_t dmr_rx; extern Slots dmr;
void heard_stamps(uint32_t at[2]);
int heard_snapshot(unsigned,Heard *);
extern uint8_t dmr_state;                                      /* 0 not in place, 1 guard only, 2 works, 3 the old firmware is not as expected */
int  dmr_guard(void);                                          /* nothing the radio receives makes it answer; 1 = in place */
void dmr_tuned(int digital);                                   /* after every switch */
void dmr_watch(void);                                          /* every pass of the main loop */
void dmr_off(void);                                            /* the old screen comes up: it gets the calls of its channel and no others */
int  dmr_call(void);                                           /* a call is open */
int  dmr_works(void);
int dmr_write(const uint16_t *text,int n,uint32_t to,int one);                 /* 1 begun, 0 refused and said so, -1 not in this build, -2 no own number, -3 not possible now */
int dmr_written(void);                                        /* 0 still going on, 1 sent, 2 not */
uint32_t dmr_person(void),dmr_contact(void);                                    /* the group or number the channel itself would call, 0 = none */
int  dmr_known(const Heard*);                                  /* a call for this channel: its groups, its number, a call to all. Also when the channel has no group at all: then nothing is foreign */
#endif
