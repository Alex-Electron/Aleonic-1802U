/* Private listening history. Never a source for TX or a recorder slot.
   The 7 padding regions begin after all 3636 long recording blocks. */
enum { AIR_BANK=448, AIR_CAP=7*AIR_BANK, AIR_OFF=HQ_STRIDE-AIR_BANK*48 };
_Static_assert(LONG_BLOCKS*48<=AIR_OFF,"Air Log and long clip overlap");
typedef struct { u32 event,hz,begin,end; } AirClip;
static AirClip air_clips[32];
static volatile u32 air_event,air_next;
static u32 air_read;
static u8 air_playing;
static u8 *air_block(u32 seq){
    unsigned pos=seq%AIR_CAP;
    return LONG_DATA(pos/AIR_BANK)+AIR_OFF+(pos%AIR_BANK)*48;
}
/* Only a confirmed, fresh analogue event can open the input. */
void air_bind(u32 event,u32 hz){
    u32 irq=irq_off();
    air_event=0;
    if(event && hz==rf_hz && !replay_left){
        air_clips[event&31]=(AirClip){event,hz,air_next,air_next};
        air_event=event;
    }
    irq_back(irq);
}
static unsigned air_size(u32 event,u32 hz){
    const AirClip *a=&air_clips[event&31];
    if(!event || a->event!=event || a->hz!=hz || air_next-a->begin>AIR_CAP)return 0;
    return a->end-a->begin;
}
int air_writing(u32 event,u32 hz){
    return event && air_event==event && air_clips[event&31].hz==hz &&
        air_next!=air_clips[event&31].begin;
}
int air_has(u32 event,u32 hz){
    u32 irq=irq_off();
    int ok=air_size(event,hz)>=4;
    irq_back(irq);
    return ok;
}
int air_play(u32 event,u32 hz){
    u32 irq=irq_off();
    unsigned n=air_size(event,hz);
    int ok=n>=4 && !air_event && !last_busy() && !joined && !staged;
    if(ok){
        air_read=air_clips[event&31].begin;
        air_playing=1;
        clock_rp=(ReplayTime){n,n,0,0};
        play_gain=4096;
        replay_left=n;
    }
    irq_back(irq);
    return ok;
}
static void air_feed(const int16_t *y){
    AirClip *a=&air_clips[air_event&31];
    if(core_state!=CORE_RX || rf_am || rf_hz!=a->hz || air_next==0xffffffffu){
        air_event=0;return;
    }
    rp_pack(air_block(air_next),y);
    a->end=++air_next;
    /* A single long transmission retains only its most recent 47 s. */
    if(a->end-a->begin>AIR_CAP)a->begin=a->end-AIR_CAP;
}
