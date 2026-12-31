#ifndef DISCOVERY_H
#define DISCOVERY_H
/* Stable session rows. Never hold pointers into AirLog's rotating ring. */
enum { DISC_CAP=64 };
typedef struct { RLCall last; uint32_t total; uint16_t calls; uint8_t known,wide; uint32_t previous_sub; } Discovery;
static Discovery discovered[DISC_CAP];
static uint8_t disc_count,disc_pos,disc_view,disc_full;
static void discover(const RLCall *a,int wide){
    unsigned i=0;
    while(i<disc_count && (discovered[i].last.hz!=a->hz || discovered[i].last.mode!=a->mode))i++;
    if(i==DISC_CAP){disc_full=1;return;}
    Discovery *d=&discovered[i];
    if(i==disc_count){
        disc_count++;
        for(unsigned c=0;c<SPARE;c++)if(rec_type(c) && rec_hz(c)==a->hz){d->known=1;break;}
    }
    uint32_t delta=a->span;
    if(d->last.event==a->event){
        if(delta<d->last.span)return;
        delta-=d->last.span;
    }else if(d->calls<65535)d->calls++;
    d->total=UINT32_MAX-d->total<delta?UINT32_MAX:d->total+delta;
    /* Historical display only. Never copy a past tone to an event or channel. */
    if(a->sub)d->previous_sub=a->sub;
    d->last=*a;d->wide=!!wide;
}
#endif
