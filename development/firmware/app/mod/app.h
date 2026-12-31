/* Pages and keys. Knows the radio only through radio.h; draws only through ui/pages.h */
#ifndef APP_H
#define APP_H
#include <stdint.h>
/* Copy validated SAT1 to volatile storage. NULL,0 clears it. */
#define APP_SAT_CAPACITY 8192u
int app_sat_plan(const uint8_t *,uint32_t);
#include "night.h"
void unpack_labels(void);
int app_zone_rx(void);
int app_smart_fm(void);
#define VERSION "0.18.7"
extern u8 long_press,key_shift; /* threshold in 100 ms units, active modifier mask */
enum { KEY_DOWN,KEY_HELD,KEY_REPEAT,KEY_SHORT,KEY_SHIFTED,KEY_LONG };      /* HELD once at Long press, REPEAT every 0.12 s after that; SHORT, LONG: released before and after HELD; SHIFTED: pressed while the key above PTT or the lower one below it is held. Those two get no SHORT or LONG then */
u32  millis(void);                                     /* main.c: the one clock of keys, scan and pages */
void app_init(void);
void app_key(u32 code,int how);
void app_turn(int d);                                  /* d clicks of the knob, clockwise > 0 */
void app_twist(int d);                                 /* the same with TOP or SIDE 2 held */
int app_may_send(void); u32 app_send_hz(void),app_send_tone(void),app_send_power(void); void app_refused(void),app_no_call(int me),app_no_relay(void); u32 radio_sending_to(void); int radio_calling(void),radio_voice(void); u32 radio_sent_for(void);      /* while sending: DMR number (bit 24: a person), a repeater is waited for, level 0..38, seconds */      /* PTT: allowed at all, where, with which tone; the note when it is not */
void app_enter(void);                                  /* our screen comes up: tune again what it shows */
void app_tick(u32 ms,int visible);                     /* every pass: tunes, follows the radio, runs a scan; with Night in front only the block is watched */
int  app_urgent(void);                                 /* 1 full frame, 2 HD waterfall rows only */
int  app_busy(void);                                   /* a scan runs: call app_tick often. 2: range sweep, 3: fast looks at channels; both sleep at every step themselves */
int  app_dirty(void);                                  /* 1: something changed, a new frame is worth drawing; 2: only the level bars, rows BARS_Y on */
#define BARS_Y 73
#define BARS_H 16
void app_draw(void);
void state_poll(u32 ms);                               /* every pass, whatever is on the screen: the last state goes into the flash chip */
void app_retune(void);                                 /* somebody else has used the receiver */
void app_leave(void);                                  /* Night's screen comes back: end a scan, leave a stored channel tuned */
void app_pause(void);                                  /* a computer reads or writes: scan and monitor end */
void app_resume(void);                                 /* it has finished: tune again what we had */
void app_link(int what);                               /* draws the page for it, LINK_... of link.h */
extern u32 app_live[16];                               /* what is shown, for a program on the computer: app/SPEC.md. Word 1 = 0: nothing of ours is on the screen */
u32  app_state(void);                                  /* for the report: page<<24 | scan item */
#endif
