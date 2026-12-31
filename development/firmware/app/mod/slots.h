/* Which of the two time slots of a DMR repeater the old firmware is shown, and which calls. It believes that it listens to one slot, with its own colour code;
   every report of the radio core (one burst, every 30 ms, the slots in turn) is changed here before it reads it. No radio address in here: test/slots_test.c.
   Reasons and the layout of a report: Research/dmr-one-channel.md */
#ifndef SLOTS_H
#define SLOTS_H
#include <stdint.h>
typedef struct { uint32_t to,from,at; uint8_t kind,cc,crypt,known,key,alg,got,part[4][7],lc_age; /* Reports since addressing LC, saturates at SLOT_LC_LIMIT. */
    uint32_t numbers_at; /* Per-slot addressing LC generation. Preserve across slots_clear. Zero is valid. */
} Heard;
/* kind: 0 group, 3 private; at: report with the last voice; known: 1 = voice heard since the channel was chosen, 2 = to and from are valid, 4 = that call has ended.
   crypt: 0 clear, 1 encrypted, 2 with a key that we have, 3 with one that we do not have; key: its number, alg: 1 ARC4, 5 AES-256. got: bit n = part[n] of the talker's own name has come */
typedef struct {
    /* set by the caller */
    uint8_t follow;                                            /* 0: change nothing, only the guard works */
    uint8_t listen;                                            /* 0 both slots, 1, 2 */
    uint8_t all;                                               /* every group, private calls, every colour code; 0: what `mine` says, own colour code */
    uint8_t guard;                                             /* requests that would make the radio answer never arrive */
    int (*mine)(uint32_t kind,uint32_t to);
    /* state. slot: the one that is heard; offer: a call was let through and the firmware has not opened it yet; keep: so many reports only slot `last` counts, for the answer in a conversation */
    volatile uint8_t slot,end; uint8_t offer,offered,keep,last,quiet[2],quiet_cc,cc,said[2];       /* said: voice bursts in a row */
    uint32_t n,dropped; Heard heard[2];
    int (*have)(uint32_t algorithm,uint32_t number);           /* set by the caller: there is such a key */
} Slots;
enum { SLOT_LC_LIMIT=14 };
enum { IN_REPEATER=1,IN_SYNC=2,IN_LOCK=4,IN_CALL=8,IN_SENDING=16 };
#define REPORT 24                                              /* bytes of a report that are looked at */
void slots_clear(Slots*);                                      /* another channel */
void slots_report(Slots*,uint8_t *r,unsigned in,unsigned own_slot,unsigned own_cc);      /* interrupt; changes r */
int  slots_empty(const Slots*);                                /* a repeater is on the air and nobody speaks in a slot that may be heard, or only for others */
int  slots_speech(const Slots*);                               /* 2: voice, burst after burst, in a slot that may be heard; with own calls only it is known to be one. 1: voice, but not certain yet */
int  slots_voice(const Slots*,int slot);                       /* somebody speaks there now */
int  slots_alias(const Heard*,char *out);                      /* the talker's own name as far as it has come, at most 16 letters and a zero; its length */
#endif
