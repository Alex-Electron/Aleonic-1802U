/* Voice recorder for RX and TX using our 450 B/s AMBE codec in PSRAM (0x82110000..0x8213FFFF, 8 slots x 24 KB). */
#ifndef REC_HOST
#include "own.h"
#endif
#include "rec.h"
#include "lastcall.h"
#include "speech.h"
#include "replay.h"

void rec_coder_reset(void);
void rec_coder_push(const int16_t *x,u8 *base,u32 index);
void rec_coder_finish(int16_t *work,u8 *base,u32 frames);

_Static_assert(REC_MAX_FRAMES%3==0,"whole DMR packets");
_Static_assert(sizeof(RecHead)==32 && 32+REC_MAX_FRAMES*9<=REC_SLOT_BYTES,"slot layout");
#ifdef REC_HOST
static union { RecHead head; u8 bytes[REC_SLOT_BYTES]; } storage[REC_SLOTS];
#define SLOT_PTR(s) (&storage[s].head)
#define SLOT_DATA(s) (storage[s].bytes+32)
#else
#define REC_BASE 0x82110000u
#define SLOT_PTR(s) ((RecHead *)(REC_BASE + (u32)(s) * REC_SLOT_BYTES))
#define SLOT_DATA(s) ((u8 *)(REC_BASE + (u32)(s) * REC_SLOT_BYTES + 32u))
#endif

u8 rec_full;
volatile u8 rec_fm_sparse, rec_dmr_new, rec_analog_new;
static volatile u8 modulated;
volatile u32 rec_pcm_drops, rec_pcm_peak, rec_ambe_drops;
u8 rec_auto, rec_manual, rec_play_spk, rec_play_slot, rec_tx_arm, rec_tx_slot;
volatile u8 rec_parrot_tx, rec_tx_active, rec_tx_session;
uint32_t rec_last_ms;

static u8 rec_open_f, cur_slot, cur_tx, cur_mode;
static u32 cur_hz, cur_from, start_ms, last_feed_ms;
static volatile u8 parrot_wait, parrot_invalid;
volatile u32 rec_carriers;
volatile uint8_t parrot_veto;
static u32 carrier_base;
static u32 binding, drops_at, busy_at, voiced, low_level, high_level;
static u8 parrot_slot; static u32 parrot_at, parrot_start;

/* IRQ-safe PCM ring (4096 samples) & raw DMR AMBE frame ring (16 frames x 9 bytes) */
enum { PCM_RING = 4096u, AMBE_RING = 16u };
#ifdef REC_HOST
static BootAudio host_boot;
#define REC_AUDIO host_boot.audio
#else
extern BootAudio loaded;
#define REC_AUDIO loaded.audio
#endif
#define pcm_q REC_AUDIO.pcm
_Static_assert(sizeof pcm_q==PCM_RING*sizeof(int16_t),"PCM queue capacity");
static volatile u32 pcm_in, pcm_out;
static u8 ambe_q[AMBE_RING][9];
static volatile u32 ambe_in, ambe_out;
/* One descriptor per 120 samples or 27 bytes. Both payload rings may
   fill simultaneously. Only the polling thread consumes descriptors. */
/* Internal IRQ queue only. RX supplies the low 24 ID bits, TX and
   analog currently use zero. No bit layout crosses a storage boundary. */
typedef struct { u32 hz,from:24,mode:2,tx:1,once:1,begin:1; } Source;
_Static_assert(sizeof(Source)==8 && REC_FM==0 && REC_AM==1 && REC_DMR==2,
               "source descriptor layout");
enum { SOURCE_RING=64 };
_Static_assert(SOURCE_RING>=PCM_RING/120+AMBE_RING/3,"source capacity");
static Source sources_q[SOURCE_RING];
static volatile u32 source_in,source_out;
static void publish_source(u32 hz,u32 from,u8 mode,u8 tx){
    /* A retune can return to the same analog channel without any
       intervening audio. Only successful RX publication consumes its
       own edge, even if the other ring or a TX producer ran first. */
    u8 begin=0;
    if(!tx){
        volatile u8 *edge=mode==REC_DMR?&rec_dmr_new:&rec_analog_new;
        begin=*edge;
        *edge=0;
    }
    sources_q[source_in%SOURCE_RING]=(Source){hz,from,mode,tx,rec_auto==3,begin};
    source_in++;
    rec_last_ms=1;
}
static int16_t enc_buf[160];
static u32 enc_have, pcm_blocks;
/* Diagnostic PCM rings occupy the first 256 KiB of each upper MiB.
   Four independent HQ streams follow each ring. Keep AMBE for DMR.
   Legacy clips (0xad) continue to use their original inline HQ data. */
enum { HQ_FRAMES=336, HQ_BASE=HQ_FRAMES*9, HQ_BLOCKS=448, HQ_TAG=0xad,
       LONG_TAG=0xae, LONG_BLOCKS=REC_MAX_FRAMES/3*4, HQ_STRIDE=0x30000 };
_Static_assert(REC_SLOTS==8 && LONG_BLOCKS*48<=HQ_STRIDE &&
               1024*256+4*HQ_STRIDE==0x100000,"PSRAM recorder layout");
#ifdef REC_HOST
static u8 long_bank[REC_SLOTS][HQ_STRIDE];
#define LONG_DATA(i) long_bank[i]
#else
#define LONG_DATA(i) ((u8 *)(0x82240000u+((u32)(i)>>2)*0x100000u+((u32)(i)&3)*HQ_STRIDE))
#endif
static u8 *hq_data(unsigned i){
    return SLOT_PTR(i)->pad[10]==LONG_TAG?LONG_DATA(i):SLOT_DATA(i)+HQ_BASE;
}
_Static_assert(32+HQ_BASE+48*HQ_BLOCKS<=REC_SLOT_BYTES,"dual stream");
static unsigned hq_blocks(const RecHead *h){
    /* ceil(3 * blocks / 4) only admits a second length at 3k frames. */
    unsigned limit=h->pad[10]==LONG_TAG?REC_MAX_FRAMES:h->pad[10]==HQ_TAG?HQ_FRAMES:0;
    if(h->mode>REC_AM || h->frames>limit ||
       !h->frames || h->pad[9]>(h->frames%3u==0))return 0;
    return h->frames*4u/3u-h->pad[9];
}

/* Only PCM consumers use the auxiliary ADPCM stream. Never substitute
   the maximum step for a damaged index in a stored clip. */
static int hq_valid(unsigned slot){
    if(slot>=REC_SLOTS)return 0;
    unsigned n=hq_blocks(SLOT_PTR(slot));
    if(!n && (SLOT_PTR(slot)->pad[10]==HQ_TAG || SLOT_PTR(slot)->pad[10]==LONG_TAG))return 0;
    const u8 *data=hq_data(slot);
    for(unsigned i=0;i<n;i++)
        if(data[48*i+2]>37)return 0;
    return 1;
}

/* Speaker & TX playback state */
/* Speaker and TX are mutually exclusive. Both reset on start. */
static Speech decoder;
static u8 rollback;
static u8 prefix[sizeof(RecHead)+20*9], packed[26*48];
static void preserve_prefix(int restore){
    u8 *a=(u8 *)SLOT_PTR(cur_slot), *b=LONG_DATA(cur_slot);
    for(unsigned i=0;i<sizeof prefix;i++){
        if(restore)a[i]=prefix[i];else prefix[i]=a[i];
    }
    for(unsigned i=0;i<sizeof packed;i++){
        if(restore)b[i]=packed[i];else packed[i]=b[i];
    }
}
static u16 play_at, tx_at;
/* Shared like decoder. A damaged header must not switch codecs mid-clip. */
static u16 stored_hq;
static int16_t decoded[160];
static u8 play_have, play_pos, tx_have, tx_pos;

static void reset_rings(void) {
    u32 irq=irq_off();
    source_in=source_out=rec_last_ms=0;
    pcm_in = pcm_out = 0;
    ambe_in = ambe_out = 0;
    enc_have = 0;
    irq_back(irq);
}

static u32 revisions[REC_SLOTS];
u32 rec_revision(unsigned slot){
    return slot<REC_SLOTS ? revisions[slot] : 0;
}
int rec_rename(unsigned slot,u32 revision,const char *name){
    if(slot>=REC_SLOTS || revisions[slot]!=revision || !name || !*name ||
       !rec_slot_head(slot) || (rec_tx_session && rec_tx_slot==slot))return 0;
    unsigned n=0;
    while(name[n]){
        if(n==9 || (u8)name[n]<32 || (u8)name[n]>126)return 0;
        n++;
    }
    RecHead *h=SLOT_PTR(slot);
    for(unsigned i=0;i<9;i++)h->pad[i]=i<n?name[i]:0;
    /* A named automatic clip is now kept. Preserve its origin. */
    return 1;
}

/* Named clips are kept independently of the rotation switch. */
static int rotation(const RecHead *h){
    if(h->pad[0] || h->pad[10]==LAST_TAG || !h->frames ||
       h->frames>REC_MAX_FRAMES || h->mode>REC_DMR)return 0;
    return h->flags==REC_AUTO ? 1 : h->flags==(REC_AUTO|REC_PROTECTED) ? 2 : 0;
}
int rec_protection(unsigned slot){
    return slot<REC_SLOTS && rec_slot_head(slot) ? rotation(SLOT_PTR(slot)) : 0;
}
int rec_toggle_protection(unsigned slot,u32 revision){
    if(!rec_protection(slot) || revisions[slot]!=revision ||
       (rec_play_spk && rec_play_slot==slot) ||
       ((rec_tx_arm || rec_tx_active || rec_tx_session) && rec_tx_slot==slot) ||
       ((parrot_wait || rec_parrot_tx) && parrot_slot==slot))return 0;
    RecHead *h=SLOT_PTR(slot);
    h->flags^=REC_PROTECTED;
    revisions[slot]++;
    if(h->flags==REC_AUTO)rec_full=0;
    return 1;
}

/* Legacy flags cannot prove automatic origin. Preserve those slots too. */
static int start_slot(u32 hz, u8 mode, u32 from, u8 is_tx, u32 now_ms, int manual) {
    unsigned candidate=REC_SLOTS, oldest=0;
    for(unsigned i=0;i<REC_SLOTS;i++){
        if(((rec_tx_arm || rec_tx_session) && rec_tx_slot==i) ||
           (rec_play_spk && rec_play_slot==i) ||
           ((parrot_wait || rec_parrot_tx) && parrot_slot==i))continue;
        const RecHead *old=SLOT_PTR(i);
        if(old->magic!=REC_MAGIC){candidate=i;break;}
        if(manual || rotation(old)!=1)continue;
        unsigned age=now_ms-old->when;
        if(candidate==REC_SLOTS || age>oldest){candidate=i;oldest=age;}
    }
    rec_full=candidate==REC_SLOTS;
    if(rec_full)return 0;
    cur_slot=(u8)candidate;
    rollback=SLOT_PTR(candidate)->magic==REC_MAGIC;
    if(rollback)preserve_prefix(0);
    revisions[candidate]++;
    RecHead *h = SLOT_PTR(cur_slot);
    h->magic = 0;
    h->hz = hz;
    h->from = from;
    h->when = now_ms;
    h->frames = 0;
    h->flags = (is_tx ? REC_FLAG_TX : 0) | (manual ? REC_MANUAL : REC_AUTO);
    for(unsigned i=0;i<sizeof h->pad;i++)h->pad[i]=0;
    h->mode = mode;
    cur_hz = hz;
    cur_from = from;
    cur_mode = mode;
    cur_tx = is_tx;
    start_ms = now_ms;
    last_feed_ms = now_ms;
    rec_coder_reset();
    pcm_blocks=0;
    enc_have = 0;
    rec_open_f = 1;
    return 1;
}

/* One explicit selection buys at most one reply. No persistent enable. */
static int context_ok(u32 now){
    return binding && rec_carriers-carrier_base<=1u && rec_auto==3 && !parrot_invalid && now-parrot_start<60000u &&
        rec_pcm_drops==drops_at && !rec_manual && !rec_mic && !rec_play_spk &&
        !replay_left && app_parrot_context(0)==binding;
}
int rec_parrot_once(u32 now){
    if(rec_auto==3 || rec_open_f || rec_manual || rec_play_spk || rec_tx_arm ||
       rec_tx_session || rec_mic || replay_left || pcm_in!=pcm_out || ambe_in!=ambe_out)return 0;
    u32 record=app_parrot_context(1);
    if(!record || !css_idle(record))return 0;
    u32 irq=irq_off();
    int ok=css_idle(record) && pcm_in==pcm_out && ambe_in==ambe_out;
    if(ok){
        carrier_base=rec_carriers;parrot_veto=0;
        modulated=0; binding=record; drops_at=rec_pcm_drops; parrot_start=now;
        voiced=high_level=parrot_invalid=0; low_level=~0u;
        rec_auto=3;
    }
    irq_back(irq);
    return ok;
}
/* No second clip can start while 1X is pending. Recheck the sealed
   clip against its PCM count both before and after preparation. */
static int parrot_clip(void){
    if(parrot_slot>=REC_SLOTS)return 0;
    const RecHead *h=SLOT_PTR(parrot_slot);
    return h->magic==REC_MAGIC && h->mode==REC_FM && h->flags==REC_AUTO &&
        h->hz==rf_hz && h->frames>=60 && h->frames<REC_MAX_FRAMES &&
        h->frames==(pcm_blocks*3u+3u)/4u &&
        (h->pad[10]==LONG_TAG && hq_blocks(h)==pcm_blocks);
}
int rec_parrot_ready(u32 now){
    return !parrot_veto && context_ok(now) && (parrot_wait || rec_parrot_tx) &&
        now-parrot_at<250u && css_idle(binding) && busy_at==css_activity &&
        parrot_clip() &&
        (parrot_wait ? !rec_tx_arm : rec_tx_arm && rec_tx_slot==parrot_slot);
}
/* RX has already stopped. Recheck the last observed activity, binding
   and deadline after TX preparation, before enabling the amplifier. */
int rec_parrot_launch_ok(u32 now){
    return rec_parrot_tx && rec_tx_session && rec_tx_active && !rec_tx_arm &&
        rec_tx_slot==parrot_slot && parrot_clip() && busy_at==css_activity &&
        now-parrot_at<250u && !parrot_veto && context_ok(now);
}
/* Reject DC, subaudio, steady tones and wideband hiss. Heuristic only. */
static void voice_frame(const int16_t *x){
    u32 level=0,edges=0,peak=0;
    for(unsigned i=1;i<160;i++){
        int d=x[i]-x[i-1];
        u32 mag=d<0?-d:d;
        level+=mag;
        if(mag>peak)peak=mag;
        edges+=(x[i]<0)!=(x[i-1]<0);
    }
    if(level<160*60 || edges<6 || edges>60)return;
    /* A tone can change gain between frames. Require irregular slopes
       within the frame too. 20*spread <= 40*159*65535 fits in u32. */
    int mean=level/159;
    u32 spread=0;
    for(unsigned i=1;i<160;i++){
        int d=x[i]-x[i-1];
        int dev=(d<0?-d:d)-mean;
        spread+=dev<0?-dev:dev;
    }
    if(spread*20<=level*11 || peak<2u*mean)return;
    voiced++;
    if(level<low_level)low_level=level;
    if(level>high_level)high_level=level;
}

static void finish_slot(u32 now_ms) {
    if (rec_mic) rec_mic_close();
    if (!rec_open_f) return;
    RecHead *h = SLOT_PTR(cur_slot);
    unsigned complete=h->frames;
    if(h->mode!=REC_DMR && complete>=20 && enc_have && complete<REC_MAX_FRAMES){
        while(enc_have<160)enc_buf[enc_have++]=0;
        rec_coder_push(enc_buf,SLOT_DATA(cur_slot),h->frames);
        h->frames++;
        enc_have=0;
    }
    if (complete >= 20u) {
        if(h->mode!=REC_DMR)rec_coder_finish(enc_buf,SLOT_DATA(cur_slot),h->frames);
        if(h->mode!=REC_DMR && pcm_blocks && pcm_blocks<=LONG_BLOCKS){
            h->pad[9]=(u8)(h->frames*4u/3u-pcm_blocks);
            h->pad[10]=LONG_TAG;
        }
        h->magic = REC_MAGIC;
        if (!parrot_veto && context_ok(now_ms) && !cur_tx && h->mode==REC_FM && complete>=60 &&
            h->frames<REC_MAX_FRAMES && modulated>=30 && voiced>=30 && high_level>2*low_level &&
            !rec_tx_arm && !rec_tx_active && !rec_parrot_tx && css_idle(binding)) {
            busy_at=css_activity;
            parrot_slot = cur_slot;
            parrot_wait = 1;
            parrot_at = now_ms + 600u;
        }
    } else if(rollback){
        /* At most 19 PCM frames (26 blocks), or 18 DMR frames. */
        preserve_prefix(1);
    } else {
        h->magic = 0;
        h->frames = 0;
    }
    if(rec_auto==3 && !parrot_wait)rec_parrot_abort();
    rec_open_f = 0;
    rec_manual = 0;
}

static void push_pcm_irq(const int16_t *p120, u32 hz, u8 mode, u32 from, u8 is_tx) {
    if(mode!=REC_FM && mode!=REC_AM){rec_pcm_drops++;return;}
    u32 irq=irq_off();
    u32 used=pcm_in-pcm_out;
    if (used > PCM_RING - 120u) { rec_pcm_drops++; irq_back(irq); return; }
    if (used+120u>rec_pcm_peak) rec_pcm_peak=used+120u;
    for (u32 i = 0; i < 120u; i++) {
        pcm_q[(pcm_in + i) % PCM_RING] = p120[i];
    }
    pcm_in += 120u;
    publish_source(hz,from,mode,is_tx);
    irq_back(irq);
}

int rec_sparse_block(const int16_t *x){
    /* A 15 ms block spans just over two DCS bits. Count slope reversals
       before de-emphasis and filtering can turn each step into ringing.
       Only qualify history onset and automatic reply, never mute audio. */
    /* Track excursions from each extremum, ignoring small steps and
       reversals inside a 256-count band. */
    int direction=0, extreme=x[0];
    unsigned turns=0;
    for(unsigned i=1;i<120 && turns<4;i++){
        int d=x[i]-extreme;
        if(d>256 || d< -256){
            int sign=d>0?1:-1;
            turns+=direction==-sign;
            direction=sign;
            extreme=x[i];
        }else if((direction>0 && d>0) || (direction<0 && d<0))extreme=x[i];
    }
    return turns<4;
}

void rec_feed_rx(const int16_t *pcm120, uint32_t hz, uint8_t mode) {
    if (rec_mic || rec_play_spk || !rec_auto) return;
    if(rec_auto==3 && (mode!=REC_FM || rec_parrot_tx || parrot_wait)){parrot_invalid=1;return;}
    if(rec_auto==3 && !rec_fm_sparse && modulated<30)modulated++;
    push_pcm_irq(pcm120, hz, mode, 0, 0);
}

void rec_feed_mic(const int16_t *pcm120, uint32_t hz) {
    if (!rec_manual || !rec_mic) return;
    push_pcm_irq(pcm120, hz, REC_FM, 0, 1);
}

void rec_feed_tx_pcm(const int16_t *pcm120, uint32_t hz) {
    if (rec_tx_session || rec_tx_active || rec_auto != 2u || rec_manual) return;
    push_pcm_irq(pcm120, hz, REC_FM, 0, 1);
}

static void push_ambe_irq(const u8 *b27, u32 hz, u32 id, u8 is_tx) {
    u32 irq=irq_off();
    if (id>0xffffffu || ambe_in-ambe_out>AMBE_RING-3u){rec_ambe_drops++;irq_back(irq);return;}
    for (int f = 0; f < 3; f++) {
        u8 *d = ambe_q[ambe_in % AMBE_RING];
        for (int i = 0; i < 9; i++) d[i] = b27[f * 9 + i];
        ambe_in++;
    }
    publish_source(hz,id,REC_DMR,is_tx);
    irq_back(irq);
}

void rec_feed_dmr(const uint8_t *b27, uint32_t hz, uint32_t from) {
    /* Accepted bursts precede speaker takeover by two DMA halves.
       Keep the onset. start_slot excludes the still playing slot. */
    if (rec_mic || !rec_auto) return;
    if(rec_auto==3){parrot_invalid=1;return;}
    push_ambe_irq(b27, hz, from, 0);
}

void rec_feed_tx_dmr(const uint8_t *b27, uint32_t hz, uint32_t to) {
    if (rec_tx_session || rec_tx_active || rec_auto != 2u || rec_manual) return;
    push_ambe_irq(b27, hz, to, 1);
}

void rec_manual_stop(uint32_t now_ms) {
    if (!rec_manual) return;
    rec_mic_close();
    rec_poll(now_ms); /* Drain queued MIC blocks before closing. */
    finish_slot(now_ms);
    /* RX may already be queued behind the last MIC block. */
}

/* CORE_DMR cannot produce new analogue RX blocks. Finish queued PCM
   and the codec lookahead before an IRQ can use coder_frame scratch.
   Leave a digital recording open for normal source transitions. */
void rec_before_dmr_voice(uint32_t now_ms){
    if(rec_manual){rec_manual_stop(now_ms);return;}
    if(pcm_in!=pcm_out)rec_poll(now_ms);
    if(rec_open_f && cur_mode!=REC_DMR)finish_slot(now_ms);
}

void rec_manual_toggle(uint32_t hz, uint8_t mode, uint32_t now_ms) {
    if (rec_manual) {
        rec_manual_stop(now_ms);
    } else {
        (void)mode;
#ifdef OWN_TX
        if(tx_on || relay)return;
#endif
        if(rec_tx_arm || rec_tx_session || rec_auto==3)return;
        rec_play_stop();
        if(rec_open_f)finish_slot(now_ms);
        reset_rings();
        if (rec_mic_open()) {
            if(!start_slot(hz, REC_FM, 0, 1, now_ms, 1)){rec_mic_close();return;}
            rec_manual = 1;
        }
    }
}

void rec_parrot_abort(void) {
    if(rec_parrot_tx)rec_tx_arm=0;
    if(rec_auto==3u)rec_auto=0;
    binding=0;
    parrot_wait = 0;
    rec_parrot_tx = 0;
}

uint32_t rec_active_ms(uint32_t now_ms) {
    return rec_open_f ? now_ms - start_ms : 0;
}

void rec_poll(uint32_t now_ms) {
    int got = 0;
    if(!rec_tx_session && (binding || rec_parrot_tx || rec_auto==3) &&
       (!context_ok(now_ms) || ((parrot_wait || rec_parrot_tx) &&
        (busy_at!=css_activity || !css_idle(binding) ||
         ((int32_t)(now_ms-parrot_at)>=0 && !rec_parrot_ready(now_ms)))))) rec_parrot_abort();
    if (parrot_wait && (int32_t)(now_ms - parrot_at) >= 0) {
        parrot_wait = 0;
        rec_tx_slot = parrot_slot;
        rec_tx_arm = 1;
        rec_parrot_tx = 1;
    }

    /* Take metadata under the producer lock. Keep payload reserved
       until copied. No codec or PSRAM processing under the lock. */
    for (;;) {
        u32 irq=irq_off();
        if (rec_last_ms) { rec_last_ms = 0; last_feed_ms = now_ms; got = 1; }
        if(source_in==source_out){irq_back(irq);break;}
        Source src=sources_q[source_out%SOURCE_RING];
        /* rec_mic_close clears rec_mic before shutting down the port.
           Leave any intervening RX for the next poll after MIC commit. */
        if(rec_manual && !rec_mic && !src.tx){irq_back(irq);break;}
        source_out++;
        irq_back(irq);
        /* Late LC on the same uninterrupted RX call identifies the onset. */
        if(rec_open_f && !src.begin && !cur_tx && !src.tx && cur_mode==REC_DMR &&
           src.mode==REC_DMR && src.hz==cur_hz && !cur_from && src.from)
            SLOT_PTR(cur_slot)->from=cur_from=src.from;
        if(rec_open_f && (src.begin || src.mode!=cur_mode || src.hz!=cur_hz ||
                          src.from!=cur_from || src.tx!=cur_tx)){
            if(rec_auto==3)rec_parrot_abort();
            int manual=rec_manual;
            finish_slot(now_ms);
            if(manual){reset_rings();return;}
        }
        /* Only FM PCM can enter the queue in 1X. Drain an existing
           clip, but never let cancelled PCM allocate a slot under RX.
           Keep later blocks published under the new mode. */
        if(!rec_open_f && src.once && rec_auto!=3){
            pcm_out+=120u;
            continue;
        }
        /* Queued IRQ blocks cannot claim a new slot after OFF. */
        if(!rec_open_f && (!rec_auto || !start_slot(src.hz,src.mode,src.from,src.tx,now_ms,0))){
            /* A playing AUTO may be the last reusable slot. Retry
               before voice takeover. Payload remains reserved, so the
               producer cannot wrap over this descriptor (SOURCE_RING).
               Bound waiting even if playback never yields. */
            if(rec_auto && rec_auto!=3 && rec_play_spk && !src.tx &&
               src.mode==REC_DMR && source_in-source_out<2u &&
               now_ms-last_feed_ms<120u){
                source_out--;
                return;
            }
            rec_parrot_abort();
            reset_rings();
            return;
        }
        if(src.mode==REC_DMR){
            RecHead *h=SLOT_PTR(cur_slot);
            u32 pos=ambe_out;
            for(unsigned f=0;f<3;f++){
                const u8 *frame=ambe_q[(pos+f)%AMBE_RING];
                u8 *dst=SLOT_DATA(cur_slot)+9u*h->frames++;
                for(unsigned i=0;i<9;i++)dst[i]=frame[i];
            }
            ambe_out=pos+3;
            last_feed_ms=now_ms;
            got=1;
            if(h->frames==REC_MAX_FRAMES)finish_slot(now_ms);
            continue;
        }
        int16_t block[120];
        u32 pos=pcm_out;
        for(unsigned i=0;i<120;i++)block[i]=pcm_q[(pos+i)%PCM_RING];
        pcm_out=pos+120;
        RecHead *h=SLOT_PTR(cur_slot);
        if(pcm_blocks<LONG_BLOCKS)
            rp_pack(LONG_DATA(cur_slot)+48*pcm_blocks,block);
        pcm_blocks++;
        for(unsigned i=0;i<120;i++){
            enc_buf[enc_have++]=block[i];
            if(enc_have!=160)continue;
            if(rec_auto==3)voice_frame(enc_buf);
            rec_coder_push(enc_buf,SLOT_DATA(cur_slot),h->frames);
            h->frames++;
            enc_have=0;
            if(h->frames==REC_MAX_FRAMES)break;
        }
        last_feed_ms=now_ms;
        got=1;
        if (h->frames >= REC_MAX_FRAMES) {
            int manual=rec_manual;
            if(manual){
                /* Stop MIC production while manual still excludes TX.
                   Discard only excess MIC PCM, retaining RX from close. */
                if(rec_mic)rec_mic_close();
                while(source_out!=source_in && sources_q[source_out%SOURCE_RING].tx){
                    pcm_out+=120u;
                    source_out++;
                }
            }
            finish_slot(now_ms);
            if(manual)break;
        }
    }

    if (rec_open_f && !got && !rec_manual && now_ms - last_feed_ms >= 1000u) {
        finish_slot(now_ms);
    }
}

/* Speaker only. Q12 gain, one 15 ms block of peak lookahead.
   No boost requested below mean |PCM| 192. No extra buffering. */
volatile u8 rec_level;
static int play_gain;
static void play_level(int16_t *y){
    if(!rec_level){play_gain=4096;return;}
    int peak=1,sum=0;
    for(int i=0;i<120;i++){
        int a=y[i];if(a<0)a=-a;
        sum+=a;if(a>peak)peak=a;
    }
    int goal=sum<192*120?4096:(3600*120*4096)/sum;
    if(goal>12288)goal=12288;
    int limit=(28000*4096)/peak;
    int g=play_gain;
    if(g>limit)g=limit;
    if(goal>limit)goal=limit;
    int delta=goal-g;
    int step=delta<0?delta/2:delta/16;
    if(!step)step=delta;
    play_gain=g+step;
    for(int i=0;i<120;i++){
        int v=y[i]*(g+step*(i+1)/120);
        y[i]=(int16_t)((v+2048)>>12);
    }
}

int rec_play_start(uint8_t slot) {
    if (slot >= REC_SLOTS) return 0;
    const RecHead *h = SLOT_PTR(slot);
    if((h->flags&LAST_FLAG) || h->pad[10]==LAST_TAG){
            if(h->flags!=LAST_FLAG || h->pad[10]!=LAST_TAG || h->pad[9] ||
               (h->mode!=REC_FM && h->mode!=REC_DMR) || h->frames>LAST_LIMIT)return 0;
            for(unsigned j=0;j<h->frames;j++)if(SLOT_DATA(slot)[48*j+2]>37)return 0;
        }
        if (h->magic != REC_MAGIC || !h->frames || h->frames>REC_MAX_FRAMES) return 0;
    if (rec_open_f || rec_tx_session || !hq_valid(slot)) return 0;
    rec_parrot_abort();
    u32 s = irq_off();
    decoder.chance=0; /* Restart stored AMBE with the same noise sequence as export. */
    speech_reset(&decoder);
    play_at = 0;
    play_have = play_pos = 0;
    play_gain=4096;
    stored_hq=hq_blocks(h);
    rec_play_slot = slot;
    rec_play_spk = 1;
    irq_back(s);
    return 1;
}

void rec_play_stop(void) {
    u32 s = irq_off();
    rec_play_spk = 0;
    play_have = play_pos = 0;
    irq_back(s);
}

static int pull_stored(int16_t out[120]) {
    if (!rec_play_spk) return 0;
    const RecHead *h = SLOT_PTR(rec_play_slot);
    if (h->magic != REC_MAGIC || !h->frames || h->frames>REC_MAX_FRAMES ||
        hq_blocks(h)!=stored_hq) { rec_play_spk = 0; return 0; }
    const u8 *data = SLOT_DATA(rec_play_slot);
        if((h->flags&LAST_FLAG) || h->pad[10]==LAST_TAG){
            if(h->flags!=LAST_FLAG || h->pad[10]!=LAST_TAG || h->pad[9] ||
               (h->mode!=REC_FM && h->mode!=REC_DMR) || play_at>=h->frames ||
               h->frames>LAST_LIMIT || data[48u*play_at+2]>37){rec_play_spk=0;return 0;}
            rp_unpack(data+48u*play_at++,out);
            return 1;
        }
    if(stored_hq){
        if(play_at<stored_hq){
            data=hq_data(rec_play_slot);
            if(data[48u*play_at+2]>37){rec_play_spk=0;return 0;}
            rp_unpack(data+48u*play_at++,out);
            return 1;
        }
        play_at=h->frames; /* same silent final block as the AMBE path */
    }
    u32 n = 0;
    while (n < 120u) {
        if (play_pos >= play_have) {
            if (play_at >= h->frames) {
                while (n < 120u) out[n++] = 0;
                rec_play_spk = 0;
                return 1;
            }
            speech_frame(&decoder, data + (u32)play_at * 9u, decoded);
            play_at++;
            play_have = 160u;
            play_pos = 0;
        }
        out[n++] = decoded[play_pos++];
    }
    return 1;
}

int rec_pull_pcm(int16_t out[120]){
    if(!pull_stored(out))return 0;
    play_level(out);
    return 1;
}

int rec_tx_candidate(unsigned slot){
    if(slot>=REC_SLOTS)return 0;
    const RecHead *h=rec_slot_head(slot);
    return h && !(h->flags&LAST_FLAG) && h->pad[10]!=LAST_TAG &&
           h->frames && h->frames<=REC_MAX_FRAMES;
}
int rec_tx_valid(void){
    return rec_tx_candidate(rec_tx_slot);
}
int rec_tx_select(unsigned slot){
    if(rec_tx_session || (slot!=REC_SLOTS && !rec_tx_candidate(slot)))return 0;
    rec_parrot_abort();
    rec_tx_arm=0;
    if(slot<REC_SLOTS){rec_tx_slot=(u8)slot;rec_tx_arm=1;}
    return 1;
}
int rec_tx_pcm_begin(void){
    return hq_valid(rec_tx_slot) && rec_tx_begin();
}
int rec_tx_begin(void) {
    if (rec_tx_session || !rec_tx_arm || !rec_tx_valid()) return 0;
    rec_play_stop();
    if(rec_parrot_tx)rec_tx_arm=0;
    rec_tx_session=1;
    decoder.chance=0; /* Restart stored AMBE with the same noise sequence as export. */
    speech_reset(&decoder);
    tx_at = 0;
    tx_have = tx_pos = 0;
    stored_hq=hq_blocks(SLOT_PTR(rec_tx_slot));
    rec_tx_active = 1;
    return 1;
}

int rec_tx_pull_pcm(int16_t out[120]) {
    if (!rec_tx_active) return 0;
    const RecHead *h = SLOT_PTR(rec_tx_slot);
    if (!rec_tx_valid() || hq_blocks(h)!=stored_hq) { rec_tx_active = 0; rec_parrot_abort(); return 0; }
    const u8 *data = SLOT_DATA(rec_tx_slot);
    if(stored_hq){
        if(tx_at<stored_hq){
            data=hq_data(rec_tx_slot);
            if(data[48u*tx_at+2]>37){rec_tx_active=0;rec_parrot_abort();return 0;}
            rp_unpack(data+48u*tx_at++,out);
            return 1;
        }
        tx_at=h->frames; /* same silent final block as the AMBE path */
    }
    u32 n = 0;
    while (n < 120u) {
        if (tx_pos >= tx_have) {
            if (tx_at >= h->frames) {
                while (n < 120u) out[n++] = 0;
                rec_tx_active = 0;
                /* FM drains queued blocks before dropping the automatic key. */
                return 1;
            }
            speech_frame(&decoder, data + (u32)tx_at * 9u, decoded);
            tx_at++;
            tx_have = 160u;
            tx_pos = 0;
        }
        out[n++] = decoded[tx_pos++];
    }
    return 1;
}

int rec_tx_pull_ambe(uint8_t out[27]) {
    if (!rec_tx_active) return 0;
    const RecHead *h = SLOT_PTR(rec_tx_slot);
    if (!rec_tx_valid()) { rec_tx_active = 0; return 0; }
    /* A shortened slot can end at the cursor. Fill all three frames
       with silence below instead of returning the prior burst untouched. */
    const u8 *data = SLOT_DATA(rec_tx_slot);
    for (int f = 0; f < 3; f++) {
        if (tx_at < h->frames) {
            const u8 *s = data + (u32)tx_at * 9u;
            for (int i = 0; i < 9; i++) out[f * 9 + i] = s[i];
            tx_at++;
        } else {
            static const u8 sil[9] = {0xb9, 0xe8, 0x81, 0x52, 0x61, 0x73, 0x00, 0x2a, 0x6b};
            for (int i = 0; i < 9; i++) out[f * 9 + i] = sil[i];
        }
    }
    if (tx_at >= h->frames) { rec_tx_active = 0; rec_parrot_tx = 0; return 0; }
    return 1;
}

void rec_tx_end(void) { rec_tx_active = rec_tx_session = 0; rec_parrot_abort(); }

const RecHead *rec_slot_head(uint8_t slot) {
    if (slot >= REC_SLOTS) return 0;
    const RecHead *h = SLOT_PTR(slot);
    return h->magic == REC_MAGIC ? h : 0;
}

void rec_slot_delete(uint8_t slot) {
    if (slot >= REC_SLOTS || (rec_tx_session && rec_tx_slot==slot) ||
        (rec_open_f && cur_slot==slot)) return;
    if((parrot_wait || rec_parrot_tx) && parrot_slot==slot)rec_parrot_abort();
    rec_full=0;
    if (rec_play_spk && rec_play_slot == slot) rec_play_stop();
    if (rec_tx_arm && rec_tx_slot == slot) rec_tx_arm = 0;
    revisions[slot]++;
    SLOT_PTR(slot)->magic = 0;
    SLOT_PTR(slot)->frames = 0;
}

/* Private speaker history. Never expose a recorder slot or a TX source. */
#ifdef __mips__
#define TS_BANK (LONG_DATA(7)+LONG_BLOCKS*48)
#endif
#include "timeshift.h"
static TimeShift delay_rx;
volatile u32 shift_status;
static void shift_publish(void){
    shift_status=delay_rx.mode | (delay_rx.lost<<2) | (delay_rx.count<<8);
}
static Replay instant;
volatile u32 replay_left,replay_blocks;
/* Each admitted message has >=4 blocks, except a clipped oldest one.
   Lengths use the same eviction order as the audio. No scan in IRQ. */
enum { MSG_MASK=1023, MSG_GAP=16, MSG_BEEP=4 };
/* Only live entries are ever read. Each new entry is initialized by
   message_push. The last 2 KiB of slot 8's long-bank stride are outside
   both its maximum payload and the diagnostic rings. */
#ifdef __mips__
_Static_assert(LONG_BLOCKS*48+(MSG_MASK+1)*2<=HQ_STRIDE,"replay metadata overlap");
#define lengths ((uint16_t *)(LONG_DATA(7)+HQ_STRIDE-(MSG_MASK+1)*2))
#else
static uint16_t lengths[MSG_MASK+1];
#endif
static unsigned oldest,messages,joined,chain,offset;
static unsigned staged,hits;
#define lead REC_AUDIO.onset
_Static_assert(sizeof lead==8*RP_N*sizeof(int16_t),"onset capacity");
static ReplayTime clock_rp;
static void message_break(void){
    joined=staged=hits=0;
}
static void history_clear(void){
    ts_live(&delay_rx);shift_publish();
    rp_clear(&instant);
    message_break();
    messages=oldest=0;
}
static void append_block(const int16_t *y){
    if(instant.count==rp_cap(&instant) && !--lengths[oldest]){
        oldest=(oldest+1)&MSG_MASK;
        messages--;
    }
    lengths[(oldest+messages-1)&MSG_MASK]++;
    rp_push(&instant,y);
}
static void last_stage(void),last_begin(void),last_continue(void);
static void message_push(const int16_t *y,int skip){
    if(instant.hold)return;
    if(joined){last_continue();append_block(y);return;}
    /* Keep onset, qualify four active blocks in the last 120 ms.
       Reject silence, DC and residual low-frequency signalling. */
    unsigned level=0,edges=0;
    int16_t *block=lead[staged&7];
    for(int i=0;i<RP_N;i++){
        block[i]=i<skip?0:y[i];
        if(!i)continue;
        int d=block[i]-block[i-1];
        level+=d<0?-d:d;
        edges+=(block[i]<0)!=(block[i-1]<0);
    }
    last_stage();staged++;
    hits=((hits<<1)|(!rec_fm_sparse && level>=RP_N*40 && edges>=5 && edges<=55))&255;
    unsigned n=0;
    for(unsigned h=hits;h;h&=h-1)n++;
    if(n<4)return;
    lengths[(oldest+messages++)&MSG_MASK]=0;
    joined=1;last_begin();
    for(unsigned i=staged>8?staged-8:0;i<staged;i++)append_block(lead[i&7]);
}
ReplayTime replay_time(void){
    u32 irq=irq_off();
    ReplayTime t=clock_rp;
    if(!replay_left){t.current=t.total=t.more=0;t.chain=chain;}
    irq_back(irq);
    return t;
}
int replay_mode(unsigned value){
    u32 irq=irq_off();
    int ok=!replay_left && value<=1;
    if(ok)chain=value;
    irq_back(irq);
    return ok;
}
void replay_clear(void){
    air_bind(0,0);
    u32 irq=irq_off();
    history_clear();
    replay_left=replay_blocks=0;
    irq_back(irq);
}
static int replay_busy(void){
#ifdef OWN_TX
    if(tx_on || relay || !(GPIO_IN&2))return 1;
#endif
    return rec_play_spk || rec_tx_active || rec_parrot_tx || rec_mic ||
           mic_state || rec_tx_arm || rec_auto==3;
}
#include "lastcall_impl.h"
#include "air_audio.h"
    static unsigned beep,back_blocks;
static void cue_message(void){
    unsigned len=lengths[(oldest+messages-1-offset)&MSG_MASK];
    play_gain=4096;
    back_blocks+=len;
    rp_pos(&instant,back_blocks);
    instant.left=clock_rp.current=len;
}
void replay_stop(void){
    u32 irq=irq_off();
    instant.left=replay_left=0;
    irq_back(irq);
}
int shift_command(unsigned cmd){
    u32 irq=irq_off();
    int ok=!cmd || (!replay_busy() && !replay_left);
    if(!cmd || !ok)ts_live(&delay_rx);
    else if(cmd==1)delay_rx.mode=delay_rx.mode==TS_PAUSE?TS_PLAY:TS_PAUSE;
    else if(cmd==2 && delay_rx.mode)delay_rx.mode=delay_rx.mode==TS_FAST?TS_PLAY:TS_FAST;
    shift_publish();
    irq_back(irq);
    return ok;
}
int replay_toggle(void){
    u32 irq=irq_off();
    int n;
    if(delay_rx.mode){n=-2;}else if(replay_busy() || replay_left){
        n=replay_busy()?-2:-1;
        instant.left=replay_left=0;
    }else if(!messages)n=0;
    else{
        air_playing=0;offset=beep=back_blocks=0;
        clock_rp.chain=chain;
        clock_rp.more=chain?messages-1:0;
        clock_rp.total=chain?instant.count+MSG_BEEP*clock_rp.more:
                       lengths[(oldest+messages-1)&MSG_MASK];
        cue_message();
        n=replay_left=clock_rp.total;
    }
    irq_back(irq);
    return n;
}
static void message_play(int16_t *y){
    if(air_playing){
        rp_unpack(air_block(air_read++),y);
        play_level(y);
        clock_rp.current=clock_rp.total=--replay_left;
        if(!replay_left)air_playing=0;
        return;
    }
    static const int16_t wave[8]={0,849,1200,849,0,-849,-1200,-849};
    if(instant.left){
        rp_pull(&instant,y);
        play_level(y);
        clock_rp.current=instant.left;
        if(!instant.left && clock_rp.more)beep=MSG_BEEP;
    }else{
        for(unsigned i=0;i<RP_N;i++)y[i]=wave[i&7];
        if(!--beep){offset++;clock_rp.more--;cue_message();}
    }
    clock_rp.total--;
    replay_left=clock_rp.total;
}
void replay_audio(int16_t *y,int accepted){
    if(replay_busy() || accepted<0){
        air_event=air_playing=0;
        ts_live(&delay_rx);shift_publish();
        instant.left=replay_left=0;message_break();return;
    }
    if(accepted){
        air_playing=0;
        instant.left=replay_left=0;
        /* While PMR logging, encode only once. Ordinary Replay resets on
           every hop and must not mix separate survey calls. */
        if(air_event && accepted==1){
            message_break();air_feed(y);return;
        }
        /* 2 + prefix length marks a confirmed DMR call. Keep live audio
           and time shift intact. Only Replay blanks old samples. */
        int boundary=accepted>=2 && accepted<2+RP_N;
        int split=staged && !instant.hold && (boundary || (instant.gap && gap_changed==2));
        if(split)message_break();
        else if(instant.gap && staged && !instant.hold)last_resume();
        instant.gap=0;
        message_push(y,boundary?accepted-2:0);
        /* Newly staged PCM can still be queued audio from the old call. */
        if(split)onset_mixed=1;
    }else{
        if(instant.gap<MSG_GAP && ++instant.gap==MSG_GAP)message_break();
        if(replay_left)message_play(y);
    }
    replay_blocks=instant.count;
    if(delay_rx.mode){ts_audio(&delay_rx,y,accepted);shift_publish();}
}

unsigned replay_depth(void){return 15u<<instant.depth;}
unsigned replay_held(void){return instant.hold;}
int replay_config(int depth){
    u32 irq=irq_off();
    int ok=!delay_rx.mode && !replay_busy() && !replay_left;
    if(depth){
        if(instant.hold)ok=0;
        if(ok){
            instant.depth=(instant.depth+(depth>0?1:2))%3;
            history_clear();replay_left=replay_blocks=0;
        }
    }else if(ok && instant.count){instant.hold^=1;message_break();instant.generation++;}
    else ok=0;
    irq_back(irq);return ok;
}
/* Only at startup and when applying menu defaults. No audio or hold restored. */
void replay_restore_depth(unsigned depth){
    if(depth>2)return;
    u32 irq=irq_off();
    if(instant.depth!=depth){
        instant.depth=depth;
        history_clear();replay_left=replay_blocks=0;
    }
    irq_back(irq);
}
