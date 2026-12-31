#ifndef REC_H
#define REC_H
#include <stdint.h>
/* Boot owns all words until pieces_in succeeds. Audio then owns only
   the tail. It is not zeroed on entry, even on a warm restart. */
typedef union {
    uint32_t words[2560];
    struct {
        uint32_t reserved[32];
        int16_t pcm[4096];
        int16_t onset[8][120];
    } audio;
} BootAudio;
extern volatile uint32_t replay_left,replay_blocks;
void replay_stop(void),replay_clear(void),replay_audio(int16_t *,int);
int replay_toggle(void),replay_config(int);
typedef struct { uint32_t current,total,more,chain; } ReplayTime;
ReplayTime replay_time(void);
int replay_mode(unsigned chain);
void air_bind(uint32_t event,uint32_t hz);
int air_writing(uint32_t event,uint32_t hz);
int air_has(uint32_t event,uint32_t hz);
int air_play(uint32_t event,uint32_t hz);
void replay_restore_depth(unsigned depth); unsigned replay_depth(void),replay_held(void);
int rec_tx_candidate(unsigned slot);
int rec_tx_valid(void);

enum { REC_SLOTS = 8, REC_SLOT_BYTES = 24576u, REC_MAX_FRAMES = 2727u };
enum { REC_MAGIC = 0x52454331u };
enum { REC_FM = 0, REC_AM = 1, REC_DMR = 2 };
enum { REC_FLAG_TX = 0x80u, REC_AUTO = 1, REC_MANUAL = 2, REC_IMPORT = 4, REC_PROTECTED = 16 };

typedef struct {
    uint32_t magic, hz, from, when;
    uint16_t frames, flags;
    uint8_t  mode, pad[11];
} RecHead;

extern volatile uint8_t rec_fm_sparse, rec_dmr_new, rec_analog_new;
extern volatile uint8_t rec_level;
extern uint8_t rec_auto, rec_manual, rec_play_spk, rec_play_slot, rec_tx_arm, rec_tx_slot;
extern volatile uint8_t rec_parrot_tx, rec_tx_active, rec_tx_session;
extern uint32_t rec_last_ms;
extern uint8_t rec_full;
extern volatile uint32_t rec_pcm_drops, rec_pcm_peak, rec_ambe_drops;

/* Commands 0 live, 1 pause/resume, 2 fast/normal. */
int shift_command(unsigned cmd);
extern volatile uint32_t shift_status;
void rec_poll(uint32_t now_ms);
int rec_parrot_once(uint32_t now);
int rec_parrot_launch_ok(uint32_t now);
int rec_parrot_ready(uint32_t now);
uint32_t app_parrot_context(int save);
int css_idle(uint32_t record);
extern volatile uint32_t css_activity,rec_carriers;
extern volatile uint8_t parrot_veto; /* 1 latched until rearm, 2 pending turn-off confirmation */
void rec_parrot_abort(void);
void rec_manual_toggle(uint32_t hz, uint8_t mode, uint32_t now_ms);
void rec_before_dmr_voice(uint32_t now_ms);
void rec_manual_stop(uint32_t now_ms);
int rec_sparse_block(const int16_t *pcm120);
void rec_feed_rx(const int16_t *pcm120, uint32_t hz, uint8_t mode);
void rec_feed_mic(const int16_t *pcm120, uint32_t hz);
void rec_feed_dmr(const uint8_t *b27, uint32_t hz, uint32_t from);
void rec_feed_tx_pcm(const int16_t *pcm120, uint32_t hz);
void rec_feed_tx_dmr(const uint8_t *b27, uint32_t hz, uint32_t to);

int  rec_play_start(uint8_t slot);
void rec_play_stop(void);
int  rec_pull_pcm(int16_t out[120]);

int rec_tx_select(unsigned slot); /* REC_SLOTS = OFF */
int  rec_tx_begin(void);
int  rec_tx_pcm_begin(void);
int  rec_tx_pull_pcm(int16_t out[120]);
int  rec_tx_pull_ambe(uint8_t out[27]);
void rec_tx_end(void);

const RecHead *rec_slot_head(uint8_t slot);
int rec_protection(unsigned slot); /* 0 fixed, 1 rotating, 2 protected */
int rec_toggle_protection(unsigned slot,uint32_t revision);
uint32_t rec_revision(unsigned slot);
int rec_rename(unsigned slot, uint32_t revision, const char *name);
void rec_slot_delete(uint8_t slot);
uint32_t rec_active_ms(uint32_t now_ms);

#endif
