/* Speech of a DMR call: bursts from the second processor (three frames of 20 ms each, raw bits) -> queue -> our decoder (speech.c) -> level of 0.36A -> pieces of 15 ms for the sound port.
   All of it runs in the interrupt of the sound port, which comes every 15 ms; one frame is decoded in three out of four of them */
#include "own.h"
#include "speech.h"
#include "dmr_level.h"
/* Q10 linear gain. Bound the very bottom to one LSB, never mute. */
int rx_amp(int db){
    static const uint16_t amp[]={16384,17109,17867,18658,19484,20347,21247,22188,23170,24196,25268,26386,27554,28774,30048,31379,32768};
    unsigned q=(unsigned)((db+602*16)*4096+301)/602;
    unsigned i=(q>>8)&15,shift=20-(q>>12);
    int a=amp[i]+((amp[i+1]-amp[i])*(q&255)+128)/256;
    int value=(a+(1<<(shift-1)))>>shift;
    return value?value:1;
}
int comp_gain(unsigned digital,unsigned mean,unsigned old,unsigned release){
    return comp_compute(digital,mean,old,release);
}
#include "rec.h"
volatile u8 meter_pick;
u8 meter_curve;
/* Only the sound ISR writes the three maxima. No PCM or AGC state
   is retained here. The foreground drains them once per LCD frame. */
static volatile unsigned meters[3];
void meter_feed(int source,int peak,const int16_t *pcm,int gain,int mode){
    if(source!=meter_pick)return;
    int out=0;
    for(int i=0;i<(source==1?120:160);i++){
        int a=pcm[i];if(a<0)a=-a;
        if(a>out)out=a;
    }
    if(!mode && peak<0)peak=out;
    if(!peak)return;
    int gr=0;
    if(mode && gain){
        /* rx_db is relative to 32768, unity gain here is Q10. */
        int makeup=mode==2?50*dynamics[source+1][2]-1200:0;
        gr=makeup-3010-rx_db(gain);
    }
    if(peak>(int)meters[0])meters[0]=peak;
    if(out>(int)meters[1])meters[1]=out;
    if(gr>(int)meters[2])meters[2]=gr;
}
void meter_read(int source,int *db){
    u32 irq=irq_off();
    for(int i=0;i<3;i++){db[i]=meter_pick==source?meters[i]:0;meters[i]=0;}
    meter_pick=source;
    irq_back(irq);
    for(int i=0;i<2;i++)db[i]=rx_db(db[i]);
}
enum { BURSTS=8,LATE=2 };                              /* LATE: pieces of 15 ms between the first burst and its sound, for bursts that come unevenly */
/* Direct-call boundary travels with its burst, independently of recording.
   Finish queued speech before resetting prediction and level. */
u8 voice_new,voice_cut; /* 1 + old samples in a split audio period, else 0 */
static u8 fresh[BURSTS];
static u8 q[BURSTS][27]; static volatile u32 in,out;   /* frames */
static u8 delay,missed,shut; static u32 who; static int16_t pcm[320]; static u32 have; static Speech sp; static DmrLevel lv;
volatile u8 voice_on; u32 voice_gain=1024; volatile u32 voice_count[8];      /* frames, longest and all time of decoding in TICKS, repeated, mute, repaired bits, thrown away, starts */
static int low[2];
static u8 ring[50],pos,bad,count; static u32 fer_at;
void voice_burst(const u8 *b,u32 source,int closed){
    /* Late identification on the same slot must keep the first syllable. */
    if(closed || (source>>24)!=(who>>24) ||
       (source!=who && (source&0xffffff) && (who&0xffffff))){
        in=out=0; voice_on=delay=0; pos=bad=count=0;
        who=source;
    }else if(source&0xffffff)who=source;
    shut=(u8)closed; if(closed){voice_new=0;return;}
    rec_feed_dmr(b,rf_hz,source&0xffffffu);
    /* Only discard unread frames in the burst about to be overwritten. */
    u32 slot=in/3%BURSTS,depth=in-out;
    if(depth>3*(BURSTS-1)){
        u32 drop=depth-3*(BURSTS-1);
        /* A lost first burst still separates the surviving speech. */
        if(fresh[slot]==1)fresh[(slot+1)%BURSTS]=1;
        out+=drop; voice_count[6]+=drop;
    }
    fresh[slot]=voice_new; voice_new=0;
    u8 *d=q[slot]; for(u32 i=0;i<27;i++)d[i]=b[i]; in+=3;
}
int dmr_fer(void){ return count<10 || TICKS-fer_at>4096?-1:(bad*100+count/2)/count; }
static void restart(void){
    low[0]=low[1]=0; speech_reset(&sp); lv.gain=0;
}
static int next(int16_t *y){
    const u8 *air=0; if(in!=out){
        u32 slot=out/3%BURSTS;
        if(fresh[slot]){ if(fresh[slot]==1)voice_cut=1+have; fresh[slot]=0; restart(); }
        air=q[slot]+9*(out%3); out++; missed=0;
    }else if(++missed>4)return 0;
    u32 t=TICKS; int how=speech_frame(&sp,air,y); t=TICKS-t; voice_count[0]++; if(t>voice_count[1])voice_count[1]=t; voice_count[2]+=t;
    if(how==SPEECH_REPEATED)voice_count[3]++; if(how==SPEECH_MUTED)voice_count[4]++;
    if(air){ int b=how==SPEECH_REPEATED || how==SPEECH_MUTED; if(!b)voice_count[5]+=(u32)sp.errors; if(count==50)bad=(u8)(bad-ring[pos]); else count++; ring[pos]=(u8)b; bad=(u8)(bad+b); if(++pos==50)pos=0; fer_at=TICKS; }
    for(int j=0;j<2;j++)for(int i=0;i<160;i++){ int v=y[i]-(low[j]>>12); low[j]+=v*309; y[i]=(int16_t)(v>32767?32767:v<-32768?-32768:v); }      /* nothing below 155 Hz: the small speaker cannot play it, the amplifier only labours */
    if(dmr_level)level_voice(&lv,y,who,TICKS,how>=SPEECH_REPEATED);
    else if(meter_pick==2)meter_feed(2,-1,y,1024,0);
    voice_gain=dmr_level && lv.gain?(u32)lv.last:1024; return 1;
}
int voice_pull(int16_t *y){                            /* 120 values; 0: nothing to say */
    voice_cut=0;
    if(!voice_on){
        if(shut || in-out<3)return 0;
        if(delay<LATE){ delay++; return 0; }
        voice_on=1; delay=missed=0; have=0; voice_count[7]++; if(!fresh[out/3%BURSTS])fresh[out/3%BURSTS]=2;
    }
    while(have<120){ if(!next(pcm+have)){ voice_on=0; break; } have+=160; }
    if(!voice_on){ for(u32 i=0;i<120;i++)y[i]=i<have?pcm[i]:0; have=0; return 1; }
    have-=120; for(u32 i=0;i<120;i++)y[i]=pcm[i]; for(u32 i=0;i<have;i++)pcm[i]=pcm[i+120]; return 1;
}
void voice_end(void){ u32 s=irq_off(); in=out=0; voice_on=0; delay=0; who=0; pos=bad=count=0; irq_back(s); }      /* another channel, or no DMR any more */
