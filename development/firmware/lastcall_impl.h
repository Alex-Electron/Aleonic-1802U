/* Included in rec.c after message_push and replay_busy. Only the main
   loop allocates slots. IRQ appends Replay, never writes the archive. */
_Static_assert(sizeof(RecHead)==32 && 32+48*LAST_LIMIT<=REC_SLOT_BYTES,"Last Call");
static u32 last_event,last_hz,last_mode,last_owner[REC_SLOTS],last_revision[REC_SLOTS];
static int last_conflict;
static u32 onset_hz,onset_mode,onset_event,provisional;
static int onset_mixed,gap_changed;
static unsigned last_mode_now(void){
    return core_state==CORE_DMR?3u:core_state==CORE_RX && !rf_am?1u:0u;
}
/* Do not link a qualified phrase if the pre-roll crossed a retune. */
static void last_stage(void){
    if(!staged){onset_hz=rf_hz;onset_mode=last_mode_now();onset_mixed=gap_changed=0;onset_event=provisional=0;}
    else if(onset_hz!=rf_hz || onset_mode!=last_mode_now())onset_mixed=1;
}
static void last_begin(void){
    last_event=onset_event;last_conflict=onset_mixed;
    last_hz=rf_hz;last_mode=last_mode_now();
}
static void last_continue(void){
    if(last_hz!=rf_hz || last_mode!=last_mode_now())last_conflict=1;
}
/* An event seen in a gap may belong to a later phrase. Reject only
   if audio actually resumes within this phrase. FM lacks caller IDs. */
static void last_resume(void){
    if(core_state!=CORE_RX && !gap_changed)return;
    if(joined)last_conflict=1;
    else onset_mixed=1;
}
void last_observe(u32 event,u32 hz,unsigned mode){
    u32 irq=irq_off();
    /* Anonymous DMR audio constrains the event, but cannot authorize
       a save. Only a fresh LC observed during PCM can do that. */
    u32 bound=joined?last_event:onset_event;
    if(instant.gap){
        /* Only a different confirmed event can split Replay. Missing
           identity still vetoes LAST, but is not a new conversation. */
        if(staged && bound && event && event!=bound && hz==(joined?last_hz:onset_hz) &&
           mode!=LAST_PROVISIONAL && mode==(joined?last_mode:onset_mode))gap_changed=2;
        else if(staged && !gap_changed && (!event || event!=(bound?bound:provisional)))gap_changed=1;
    }
    else if(staged && (!event || (provisional && provisional!=event) ||
                       (mode==LAST_PROVISIONAL && bound))){
        if(joined)last_conflict=1;
        else onset_mixed=1;
    }
    else if(mode==LAST_PROVISIONAL){
        if(staged)provisional=event;
    }
    else if(joined){
        if((last_event && event!=last_event) || hz!=last_hz || mode!=last_mode)
            last_conflict=1;
        else last_event=event;
    }
    else if(staged){
        if((onset_event && event!=onset_event) || hz!=onset_hz || mode!=onset_mode)
            onset_mixed=1;
        else onset_event=event;
    }
    irq_back(irq);
}
static int last_busy(void){
    return replay_busy() || replay_left || rec_tx_session || rec_open_f ||
           rec_manual || parrot_wait || shift_status;
}
int last_matches(unsigned i,u32 event,u32 hz){
    if(i>=REC_SLOTS)return 0;
    const RecHead *h=SLOT_PTR(i);
    return event && last_owner[i]==event && last_revision[i]==rec_revision(i) && h->magic==REC_MAGIC &&
           h->flags==LAST_FLAG && h->pad[10]==LAST_TAG && h->hz==hz && h->frames && h->frames<=LAST_LIMIT;
}
int last_play(u32 event,u32 hz,unsigned slot){
    if(slot>=REC_SLOTS || !last_matches(slot,event,hz))return LAST_NONE;
    if(rec_play_spk && rec_play_slot==slot){rec_play_stop();return 0;}
    if(last_busy())return LAST_BUSY;
    return rec_play_start(slot)?1:LAST_NONE;
}
/* Main loop only. No reservation: the normal recorder always wins. */
static struct {
    u32 event,hz,mode,start,from,generation,depth,cap,at,n,i,slot,revision,tuned,source;
} copy_last;
unsigned last_progress(void){
    return copy_last.n?100u*copy_last.i/copy_last.n:0;
}
int last_save(u32 event,u32 hz,unsigned mode,u32 start,u32 from){
    if(copy_last.n)return LAST_BUSY;
    unsigned slot=REC_SLOTS;
    for(unsigned i=0;i<REC_SLOTS;i++){
        if(last_matches(i,event,hz))return (int)i;
        if(slot==REC_SLOTS && SLOT_PTR(i)->magic!=REC_MAGIC)slot=i;
    }
    u32 irq=irq_off();
    if(last_busy() || joined || staged){irq_back(irq);return LAST_BUSY;}
    if(!messages || !event || event!=last_event || last_conflict ||
       hz!=last_hz || !last_mode || mode!=last_mode){
        irq_back(irq);return LAST_NONE;
    }
    unsigned n=lengths[(oldest+messages-1)&MSG_MASK];
    u32 generation=instant.generation,depth=instant.depth,cap=rp_cap(&instant);
    unsigned at=(instant.next+cap-n)%cap;
    irq_back(irq);
    if(!n || n>LAST_LIMIT)return LAST_LONG;
    if(slot==REC_SLOTS)return LAST_FULL;
    copy_last.event=event;copy_last.hz=hz;copy_last.mode=mode;
    copy_last.start=start;copy_last.from=from;copy_last.generation=generation;
    copy_last.depth=depth;copy_last.cap=cap;copy_last.at=at;
    copy_last.slot=slot;copy_last.revision=rec_revision(slot);
    copy_last.tuned=rf_hz;copy_last.source=last_mode_now();
    copy_last.i=0;copy_last.n=n;
    last_owner[slot]=0;
    return LAST_PENDING;
}
static int last_invalid(void){
    unsigned s=copy_last.slot;
    return last_busy() || joined || staged || instant.generation!=copy_last.generation ||
           instant.depth!=copy_last.depth || rf_hz!=copy_last.tuned ||
           last_mode_now()!=copy_last.source || rec_revision(s)!=copy_last.revision ||
           SLOT_PTR(s)->magic==REC_MAGIC;
}
int last_step(int cancel){
    if(!copy_last.n)return LAST_NONE;
    if(cancel){copy_last.n=0;return LAST_CHANGED;}
    unsigned slot=copy_last.slot;
    RecHead *h=SLOT_PTR(slot);
    u32 irq;
    for(unsigned k=0;k<LAST_BATCH && copy_last.i<copy_last.n;k++){
        unsigned at=copy_last.at;
        u8 raw[RP_N],*dst=SLOT_DATA(slot)+48*copy_last.i;
        irq=irq_off();
        if(last_invalid())goto abort_copy;
        if(copy_last.depth)for(unsigned j=0;j<48;j++)dst[j]=instant.packed[at][j];
        else for(unsigned j=0;j<RP_N;j++)raw[j]=instant.pcm[at][j];
        irq_back(irq);
        if(!copy_last.depth){
            int16_t pcm[RP_N];
            for(unsigned j=0;j<RP_N;j++)pcm[j]=rp_decode(raw[j]);
            rp_pack(dst,pcm);
        }
        if(++copy_last.at==copy_last.cap)copy_last.at=0;
        copy_last.i++;
    }
    if(copy_last.i<copy_last.n)return LAST_PENDING;
    irq=irq_off();
    if(last_invalid())goto abort_copy;
    h->hz=copy_last.hz;h->from=copy_last.from;h->when=copy_last.start;
    h->frames=copy_last.n;h->flags=LAST_FLAG;
    h->mode=copy_last.mode==3?REC_DMR:REC_FM;
    for(unsigned j=0;j<sizeof h->pad;j++)h->pad[j]=0;
    h->pad[10]=LAST_TAG;
    last_owner[slot]=copy_last.event;
    last_revision[slot]=++revisions[slot];
    copy_last.n=0;
    h->magic=REC_MAGIC;
    irq_back(irq);
    return (int)slot;
abort_copy:
    copy_last.n=0;
    irq_back(irq);
    return LAST_CHANGED;
}
