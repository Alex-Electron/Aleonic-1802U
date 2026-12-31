#include "app/ui/gfx.h"
typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8;
#define W(a)     (*(volatile u32*)(a))
#define TICKS    W(0xa1a02014u)        /* 16384 Hz by the book, measured 18478 */
#define SECOND_ 18478u
#define PWR      0xa1a13000u           /* bus of the power chip */
#define GPO_SET  W(0xa1a03030u)
#define GPO_CLR  W(0xa1a03034u)
#define GPIO_IN  W(0xa1a0300cu)
#define GPIO_CLR W(0xa1a03014u)
#define TX_PINS  (1u<<12|1u<<19)
#define EMPTY    0x1f0001u             /* 16 free places and nothing on the way */
enum { L_MARK,L_TURNS,L_PICTURES,L_KEY,L_PRESSED,L_FAULT,L_PINS,L_SWITCH,L_CLOCK,L_LOCK,L_ID,L_SIZE,L_STAGE,L_ERRORS,L_BAD,L_GOT,L_KNOB,L_LOST,L_RF,L_HZ,L_LEVEL,L_ZERO,L_FILTER,L_BUS,L_BUS2,L_B4,L_B6,L_DIG,L_CORE,L_READY,L_ACKS,L_REASONS,L_EVENTS,L_UNHEARD,L_SOUND,L_GAP,L_TOP,L_TONE,L_OPEN,L_RESET,L_SUPPLY,L_CONV,L_CONV2,L_PLAYED,L_LOUDEST,L_AMP,L_STARVED,L_DROPPED,L_QUEUE,L_COST,L_STALL,L_LATE,L_LEVELS,L_DC,L_TRIM,L_STATUS,L_IRQS,L_POLLS,L_CAUSE,L_EPC,L_N };
extern volatile u32 live[L_N];
void feed(void); void ms(u32); u32 millis(void); void fault(u32); int until(u32 status,u32 mask,u32 want);
enum { RF_NONE,RF_TABLES,RF_ON };
extern u32 rf_state,rf_hz;
int processor_clock(u32); int rf_tables(void); void rf_on(void),rf_off(void),rf_tune(u32); int rf_level(void); void rf_words(u32 hz,int away,u32 *row,u32 *word,u32 *count);
enum { CORE_NONE,CORE_STARTED,CORE_READY,CORE_RX,CORE_DMR,CORE_TX,CORE_DTX };
extern volatile u32 core_state;
int core_start(void); void core_hold(void),core_listen(u32),core_quiet(void),core_stop(void),core_sound(void);
#define SECOND 0x20000000u                       /* second address on the bus of the power chip: clocks and sound converter */
int power_chip(u32 word),abb(u32 r,u32 v); u32 bus_read(u32 where,u32 r);
extern volatile int rf_shifted; extern u8 afc_on; int rf_shift(int),rf_far(int); extern volatile u8 rf_side; extern u8 side_free; extern volatile u32 side_seen[5]; void rf_turn(int),rf_side_watch(void);      /* Hz away from the frequency, while it receives */
#define TEST_TOP 1500                             /* the test tone, out of 32767 */
extern u32 sound_state,sound_mode; extern u8 beeps;
extern volatile u32 fm_af[3],rec_end;       /* rec_end: the record of the played sound stands still since this piece */
 void fb_pack(void); void coder_bench(void); extern u8 fm_level,fm_nr,rf_wide,rf_am,am_gain; extern volatile int am_df_hz; extern volatile u32 am_coh; extern volatile u8 am_open,iq_cap; void am_telemetry(void); void am_reset(void); void iq_start(u32 words),iq_stop(void); extern volatile u8 sound_shut; extern u8 uart_cps,alias_tx; extern char ta_text[17]; void uart_set(int cps); int sub_take(int carrier);void css_audio(const volatile u32 *,int),css_flush(void); int nv_load(void); int rf_hop(u32 hz); void rf_width(void),rf_filters(int dmr); int core_dmr(u32 hz,int repeater); void dmr_burst(void);
int time_load(u32,u32); extern u8 knob_curve; void app_fault(u32); void light_timer(void); void core_search(void); void lamp(u32 which);
void voice_burst(const u8 *bits,u32 who,int closed),voice_end(void); int voice_pull(int16_t *y); extern volatile u8 voice_on; extern u32 voice_gain; extern u8 dmr_level;      /* voice.c */
extern volatile u32 second;                       /* ticks of A1A02014 in a second: a rough clock of its own, corrected by the sound port, which runs from the crystal */
int sound_open(void); void sound_close(void),sound_push(const volatile u32*,int),sound_cut(void),sound_beep(void),sound_ready(void),sound_turn(void),sound_follow(void),sound_mask(int);
extern volatile u8 by_irq;                        /* the sound is served by interrupts: core_take() and sound_turn() belong to them, nobody else calls these */
void core_take(void);
void chip_lock(void);
extern u8 lna_mode,lna_low; void lna_start(void),lna_follow(void); int lna_rssi(void);
#define FAR __attribute__((noinline,section(".text.far")))      /* lies in the big memory: rarely needed, not in the interrupt */
#define GPIO_SET_ W(0xa1a03010u)
int mic_open(void),mic_take(int16_t*); void mic_close(void),mic_fresh(void),mic_measure(int,int),mic_measured(void),mic_live(int); extern volatile u32 mic_now,mic_best,mic_high; extern volatile u8 mic_state,rec_mic; extern u32 mic_use; int rec_mic_open(void); void rec_mic_close(void);
#ifdef OWN_TX
extern volatile u8 tx_on,relay; extern volatile u32 tx_since; int tx_peak(void),say_level(void); void tx_guard(void),tx_follow(int allowed,u32 hz,u32 tone,u32 power); extern u8 tx_zero_ok; extern int tx_early; extern u32 tx_bits; extern volatile u8 tx_text; extern u8 text_end; void tx_relay(int slot,u32 from,int cc); int tx_talk(const u8 call[9],int cc,u32 hz,u32 power,int repeater); void coder_start(void),coder_next(const int16_t *x,u8 *air),talk_source(int16_t *x,int silent); int tx_send(const u8 (*b)[33],u32 n,u32 hz,u32 power,int repeater,int allowed); int tune_power(u32 hz,u32 p,u32 *ramp,u32 *amp);
#endif
extern u8 mic_try; void mic_follow(void);
#define IRQ_SOUND (1u<<25)                       /* of A1A01000: the play channel of the sound port */
static inline u32 irq_off(void){ u32 s; __asm__ volatile(".set push\n.set noreorder\nmfc0 %0,$12\nnop\nmtc0 $0,$12\nnop\nnop\nnop\n.set pop":"=&r"(s)::"memory"); return s; }
static inline void irq_back(u32 s){ __asm__ volatile(".set push\n.set noreorder\nmtc0 %0,$12\nnop\nnop\n.set pop"::"r"(s):"memory"); }
