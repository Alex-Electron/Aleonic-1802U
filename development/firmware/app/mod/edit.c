#include "edit.h"
void *memcpy(void*,const void*,__SIZE_TYPE__); void *memset(void*,int,__SIZE_TYPE__);
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
/* places in the block */
enum { NZONE=0xf8, CURZONE=0xfa, ZONE=0xfc, ZSIZE=0x68, NCONTACT=0x1020, HEAD=0x1022, CONTACT=0x1024, NSCAN=0x7024, SCAN=0x7028, NCHAN=0x7348, CHAN=0x734c, CSIZE=44,
       NAME=0x1234c, NGROUP=0x173c8, GROUPL=0x173cc, ALARM=0x18930, TOUCH=0x18a00, NROAM=0x18aa0, ROAM=0x18aa4 };
#define ZREC(z)  (b+ZONE+(z)*ZSIZE)
#define CREC(n)  (b+CHAN+(n)*CSIZE)
#define CNAME(n) (b+NAME+(n)*20)
#define KREC(c)  (b+CONTACT+((c)-1u)*24)

typedef uint16_t __attribute__((may_alias)) half; typedef uint32_t __attribute__((may_alias)) word;
/* the block is 4-byte aligned and so are these fields; the journal is read byte by byte */
#define H(p) (*(half*)(p))
#define W(p) (*(word*)(p))
#define CH(p) (*(const half*)(p))
#define CW(p) (*(const word*)(p))
static __attribute__((noinline)) u32 get(const u8 *p,u32 n){ u32 v=0; while(n--)v=v<<8|p[n]; return v; }
static __attribute__((noinline)) void set(u8 *p,u32 n,u32 v){ while(n--){ *p++=(u8)v; v>>=8; } }
static int same(const u8 *a,const u8 *c,u32 n){ while(n--)if(*a++!=*c++)return 0; return 1; }
static u32 fnv(u32 h,const u8 *p,u32 n){ while(n--)h=(h^*p++)*16777619u; return h; }
static u32 capped(u32 v,u32 max){ return v>max?max:v; }
/* a name as it is stored: 16 bytes, zero padded. 0 if it cannot be one: too long, no printable ASCII, nothing to be seen */
static int pad16(u8 *d,const char *s,u32 max){
    int ink=0; memset(d,0,16);
    for(u32 i=0;s[i];i++){ if(i==max || s[i]<32 || s[i]>126)return 0; d[i]=(u8)s[i]; ink|=s[i]-32; }
    return ink;
}
static u32 len16(const u8 *s){ u32 n=0; while(n<16 && s[n])n++; return n; }

static u32 nchan(const u8 *b){ return capped(CH(b+NCHAN),ED_CHANNELS); }
static u32 nzone(const u8 *b){ return capped(CH(b+NZONE),ED_ZONES); }
int ed_count(const u8 *b){ return (int)nchan(b); }
int ed_zones(const u8 *b){ return (int)nzone(b); }
int ed_contacts(const u8 *b){ return CH(b+NCONTACT); }
int ed_free(const u8 *b){ u32 n=nchan(b); return n<ED_CHANNELS?(int)n:ED_FULL; }
int ed_find_hz(const u8 *b,u32 hz,unsigned from){ for(u32 n=from;n<nchan(b);n++)if(CW(CREC(n)+4)==hz)return (int)n; return -1; }

/* What identifies a channel in the journal: mode, rx, tx, name, only values nothing but the editor changes. Of channels with one key the how-many-th it is counts too. */
static u32 key_of(const u8 *b,u32 n){ const u8 *r=CREC(n); return fnv(fnv(r[2],r+4,8),CNAME(n),16); }
static int find_chan(const u8 *b,u32 key,u32 nth){ for(u32 n=0;n<nchan(b);n++)if(key_of(b,n)==key && !nth--)return (int)n; return -1; }
/* A zone: its number, and in bits 8..23 a sum of its name. It is looked for from its number on: names or sums may be equal */
static u32 name_sum(const u8 *name){ return fnv(1,name,16)&0xffff00; }
static u32 zone_ref(const u8 *b,u32 z){ return name_sum(ZREC(z))|z; }
static int find_zone(const u8 *b,u32 ref){ for(u32 i=0;i<ED_ZONES;i++){ u32 z=(ref+i)&31; if(z<nzone(b) && !((zone_ref(b,z)^ref)>>8))return (int)z; } return -1; }
static int taken(const u8 *b,const u8 *name){ for(u32 z=0;z<nzone(b);z++)if(same(ZREC(z),name,16))return 1; return 0; }
/* A contact is number|kind<<24, as it stands in its record; 0 when record c is not in use: the old firmware frees one by its link alone */
static int contact_live(const u8 *b,u32 c){ return c-1u<ED_CONTACTS && CH(KREC(c)) && KREC(c)[7]; }
static u32 who(const u8 *b,u32 c){ return contact_live(b,c)?CW(KREC(c)+4):0; }
/* the contact that is this one (not `but`), 0 if none */
static u32 contact_of(const u8 *b,u32 id,u32 but){ for(u32 c=1;id && c<=ED_CONTACTS;c++)if(c!=but && who(b,c)==id)return c; return 0; }

/* ---- what the editor knows of a channel; 29 bytes, as they stand here, go into the journal ---- */
typedef struct { u32 rx,tx; u8 name[16]; u32 more; u8 bits; } Con;           /* more: tones rx and <<16 tx, or DMR number and <<24 group list. bits: 1 DMR, 2 wide or group call, 4 high, 8 slot 2, <<4 colour code */
#define CONTENT 29
static u32 bits_mode(u32 bits){ return bits&1?ED_DMR:ED_FM; }
static u32 content_key(const u8 *c){ return fnv(bits_mode(c[28]),c,24); }
/* A CTCSS tone may also be a place 1..50 in a table (the official program writes it so, Night has the table at 88133ba0): 67.0 Hz and the steps from there on */
static const u8 steps[49]={23,26,25,26,27,28,29,31,30,33,26,26,35,37,37,39,40,42,43,45,47,48,49,52,53,31,24,33,24,34,25,35,26,36,27,37,29,38,29,40,30,42,74,76,34,45,82,85,38};
static u32 tone(const u8 *r){
    u32 t=r[2]&3,v=CH(r)&0x3fff;
    if(t==1 && v-1u<50){ u32 k=v-1; v=670; while(k--)v+=steps[k]; }
    return t?t<<14|v:0;
}
static void set_tone(u8 *r,u32 v){ if(tone(r)!=v){ H(r)=(u16)(v&0x3fff); r[2]=(u8)(v>>14); } }
static void content(const u8 *b,u32 n,Con *c){
    const u8 *r=CREC(n); u32 v=r[3]?4:0;
    c->rx=CW(r+4); c->tx=CW(r+8); memcpy(c->name,CNAME(n),16);
    if(r[2]==ED_DMR){ u32 k=who(b,CH(r+0x0c)); v|=1|k>>31<<1|(r[0x11]==2?8:0)|r[0x10]<<4; c->more=(k&0xffffff)|(u32)r[0x2a]<<24; }
    else{ v|=r[0x19]==2?2:0; c->more=tone(r+0x1c)|tone(r+0x20)<<16; }
    c->bits=(u8)v;
}
/* content into record n; a fresh one (new, or another channel over an old one) starts as channels/plan.py makes them */
static void apply(u8 *b,u32 n,const Con *c,int fresh){
    u8 *r=CREC(n); u32 v=c->bits,mode=bits_mode(v),was;
    if(fresh){
        memset(r,0,CSIZE); H(r)=(u16)n; r[0x10]=1; r[0x1a]=1; r[0x1b]=(u8)capped(mode==ED_DMR?1:3,CH(b+NSCAN));      /* scan list 3 (FM) or 1 (DMR), if the radio has it */
        if(n==nchan(b))H(b+NCHAN)=(u16)(n+1);
    }
    was=r[2]; r[2]=(u8)mode; r[3]=v>>2&1; W(r+4)=c->rx; W(r+8)=c->tx; memset(CNAME(n),0,20); memcpy(CNAME(n),c->name,16);
    if(mode==ED_DMR){
        u32 id=c->more&0xffffff,k; if(id)id|=(u32)(id==0xffffff?ED_ALL:v&2?ED_GROUP:ED_PRIVATE)<<24;
        k=contact_of(b,id,0);
        if(!id || (k && who(b,CH(r+0x0c))!=id))H(r+0x0c)=(u16)k;         /* of two alike it keeps its own; not found: ed_apply over a block that has it no more, what stands there is newer */
        r[0x10]=(u8)(v>>4); r[0x11]=v&8?2:1; H(r+0x2a)=(u16)(c->more>>24); if(was!=ED_DMR && !CH(r+0x24))H(r+0x24)=0xffff;
    }else{ r[0x19]=v&2?2:1; set_tone(r+0x1c,c->more&0xffff); set_tone(r+0x20,c->more>>16); }
}
/* everything the journal can change, as the editor sees it */
static u32 mark(const u8 *b){
    u32 h=1; Con v;
    for(u32 n=0;n<nchan(b);n++){ content(b,n,&v); h=fnv(h,(const u8*)&v,CONTENT); }
    for(u32 z=0;z<nzone(b);z++)h=fnv(h,ZREC(z),ZSIZE);
    for(u32 c=1;c<=ED_CONTACTS;c++)if(contact_live(b,c))h=fnv(fnv(h,(const u8*)&c,2),KREC(c)+4,20);
    return h;
}

/* ---- journal: a log of what was done. An entry: kind, a, x, data ----
   a: the zone as zone_ref, bits 5..7 the how-many-th with this key the channel is; or the record of a contact.  x: the key of the channel; or who the contact was, 0 for a new one */
enum { J_ADD=1,J_SET,J_REPL,J_DEL,J_PUT,J_OUT,J_ZNEW,J_ZREN,J_ZDEL,J_CPUT,J_CDEL,J_KINDS };
static const u8 jform[J_KINDS][4]={{0,0,0,0},{0,0,29,30},{1,4,29,35},{1,4,29,35},{1,4,0,6},{3,4,0,8},{3,4,0,8},{0,0,16,17},{3,0,16,20},{3,0,0,4},{2,4,19,26},{2,4,0,7}};      /* the last: all of it */
#define UNDECIDED 0xffff                                 /* in Journal.missed: ed_replay has said ED_OTHER */
static u32 jlen(u32 kind){ return jform[kind][3]; }
/* 0 or why this journal takes no change */
static int jstop(const Journal *j){
    u32 i=0; if(j->len>sizeof j->d)return ED_BAD;
    while(i<j->len){ if(j->d[i]-1u>=J_KINDS-1u)return ED_BAD; i+=jlen(j->d[i]); }
    return i!=j->len?ED_BAD:j->missed==UNDECIDED?ED_OTHER:0;
}
/* 0 (also without a journal), or a code and nothing may be changed. x is the number of the channel here */
static int jadd(const u8 *b,Journal *j,u32 kind,u32 a,u32 x,const void *data){
    if(!j)return 0;
    const u8 *f=jform[kind]; u32 n=jlen(kind); int r=jstop(j); if(r)return r;
    if(j->len+n>sizeof j->d)return ED_JFULL;
    if(!j->len && !get(j->base,4))set(j->base,4,mark(b));
    if(kind>J_ADD && kind<=J_OUT){ u32 key=key_of(b,x),nth=0; while(x--)nth+=key_of(b,x)==key; x=key; a|=(nth&7)<<5; }
    u8 *e=j->d+j->len; *e++=(u8)kind; set(e,f[0],a); set(e+f[0],f[1],x); if(f[2])memcpy(e+f[0]+f[1],data,f[2]);
    j->len=(u16)(j->len+n); memset(j->mark,0,4); return 0;               /* a mark is good only until the next change */
}
/* The entry that already says how the channel with `key` looks may simply say the new thing, unless something behind it needs the old order:
   the new key was still in use there, or a contact has changed (it may be the one now named). Entries before `from` did not all find what they were made on: they stay.
   Zone entries follow the new key. */
static int jrewrite(const u8 *b,Journal *j,u32 key,u32 new,const Con *c){
    u8 *at=0; if(!j || jstop(j) || find_chan(b,key,1)>=0)return 0;
    for(u8 *e=j->d;e<j->d+j->len;e+=jlen(e[0])){
        u32 k=e[0]; u8 *v=e+(k==J_ADD?1:6);
        if(k>=J_CPUT)at=0;
        if(k>=J_PUT)continue;
        if(k!=J_ADD){ u32 x=get(e+2,4); if(x==key || x==new)at=0; }
        if(k!=J_DEL && content_key(v)==key)at=(v[28]^c->bits)&1 || (u32)(e-j->d)<j->from?0:v;
    }
    if(!at)return 0;
    memcpy(at,c,CONTENT); memset(j->mark,0,4);
    for(u8 *e=at+CONTENT;e<j->d+j->len;e+=jlen(e[0]))if((e[0]==J_PUT || e[0]==J_OUT) && get(e+4,4)==key)set(e+4,4,new);
    return 1;
}

/* ---- channels ---- */
int ed_get(const u8 *b,unsigned n,Chan *c){
    Con v; const u8 *r=CREC(n); u32 t;
    if(n>=nchan(b) || (r[2]!=ED_FM && r[2]!=ED_DMR))return ED_BAD;
    content(b,n,&v); memset(c,0,sizeof *c); t=v.bits;
    c->rx=v.rx; c->tx=v.tx; c->mode=r[2]; c->high=t>>2&1; c->slot=1; memcpy(c->name,v.name,16); c->power=r[0x16]<=ED_POWERS?r[0x16]:0;
    if(t&1){ c->contact=v.more&0xffffff?CH(r+0x0c):0; c->group=(u8)(v.more>>24); c->cc=(u8)(t>>4); c->slot=t&8?2:1; }
    else{ c->wide=t>>1&1; c->tone_rx=(u16)v.more; c->tone_tx=(u16)(v.more>>16); }
    return 0;
}
static u32 note_c,note_z;                                /* ed_note: the key of a channel, the zone_ref of a zone */
/* journal, then change */
static int put(u8 *b,Journal *j,u32 n,const Con *c,u32 kind){
    u32 cnt=nchan(b),new=content_key((const u8*)c),old=n<cnt?key_of(b,n):~new; Con was; int r;
    if(new!=old && find_chan(b,new,0)>=0)return ED_EXISTS;
    if(n==ED_CHANNELS)return ED_FULL;
    if(n==cnt)r=jadd(b,j,J_ADD,0,0,c);
    else{
        content(b,n,&was); if(kind!=J_REPL && new==old && same((const u8*)&was,(const u8*)c,CONTENT))return (int)n;
        r=kind!=J_REPL && jrewrite(b,j,old,new,c)?0:jadd(b,j,kind,0,n,c);
        if(!r && note_c==old)note_c=new;
    }
    if(!r){ apply(b,n,c,n==cnt || kind==J_REPL); r=(int)n; }
    return r;
}
static int band(u32 hz){ return hz-60000000u<=900000000u; }
static int take(u8 *b,Journal *j,u32 n,const Chan *c,u32 kind){
    Con v; u32 k=0,t=c->high?4:0;
    if(n>nchan(b) || !band(c->rx) || !band(c->tx) || !pad16(v.name,c->name,ED_NAME))return ED_BAD;
    v.rx=c->rx; v.tx=c->tx;
    if(c->mode==ED_DMR){
        if(c->cc>15 || c->slot-1u>1 || c->group>CH(b+NGROUP) || (c->contact && !(k=who(b,c->contact))))return ED_BAD;
        t|=1|k>>31<<1|(c->slot==2?8:0)|(u32)c->cc<<4; v.more=(k&0xffffff)|(u32)c->group<<24;
    }else{ if(c->mode!=ED_FM)return ED_BAD; t|=c->wide?2:0; v.more=c->tone_rx|(u32)c->tone_tx<<16; }
    v.bits=(u8)t; if(c->power>ED_POWERS)return ED_BAD;
    int done=put(b,j,n,&v,kind); if(done>=0)CREC(n)[0x16]=c->power;
    return done;
}
int ed_channel(u8 *b,Journal *j,unsigned n,const Chan *c){ return take(b,j,n,c,J_SET); }
int ed_replace(u8 *b,Journal *j,unsigned n,const Chan *c){ return take(b,j,n,c,J_REPL); }
/* a list of channel numbers: n goes, `last` is called n from now on. Returns the new length; freed places become 0 */
static u32 renumber(u8 *p,u32 count,u32 n,u32 last){
    half *l=(half*)p; u32 k=0;
    for(u32 i=0;i<count;i++){ u32 c=l[i]; if(c!=n)l[k++]=(u16)(c==last?n:c); }
    for(u32 i=k;i<count;i++)l[i]=0;
    return k;
}
static void one_ref(u8 *p,u32 n,u32 last,u32 gone){ u32 c=H(p); if(c==n)H(p)=(u16)gone; else if(c==last)H(p)=(u16)n; }
int ed_delete(u8 *b,Journal *j,unsigned n){
    u32 cnt=CH(b+NCHAN),last=cnt-1; int r;
    if(n>=cnt)return ED_BAD;
    if(cnt<2)return ED_LAST;
    if(cnt>ED_CHANNELS)return ED_FULL;                   /* the last one would be record 1023 */
    if((r=jadd(b,j,J_DEL,0,n,0)))return r;
    for(u32 z=0;z<nzone(b);z++){ u8 *p=ZREC(z); H(p+0x22)=(u16)renumber(p+0x28,capped(H(p+0x22),ED_MEMBERS),n,last); }
    for(u32 i=0;i<capped(H(b+NSCAN),10);i++){
        u8 *s=b+SCAN+i*0x50; s[1]=(u8)renumber(s+0x30,capped(s[1],16),n,last);
        for(u32 k=0;k<3;k++){                                                                            /* priority 1, priority 2, reply channel */
            u8 *use=s+(k<2?2+k:8),*ch=s+(k<2?4+2*k:10);
            if(*use==1 && H(ch)==n){ *use=0; H(ch)=0; }else if(H(ch)==last)H(ch)=(u16)n;
        }
    }
    for(u32 i=0;i<capped(H(b+NROAM),8);i++){ u8 *p=b+ROAM+i*0x14; H(p+2)=(u16)renumber(p+4,capped(H(p+2),8),n,last); }
    for(u32 i=0;i<8;i++)one_ref(b+ALARM+i*0x18+4,n,last,0xfffe);      /* none; 0xffff would be the channel in use */
    for(u32 i=0;i<cnt;i++)if(i!=n){ u8 *r=CREC(i); one_ref(r+0x24,n,last,(r[2]==ED_FM && !n)?0:0xffff); }      /* GPS revert; 0 in an FM record is filling */
    if(n!=last){ memcpy(CREC(n),CREC(last),CSIZE); H(CREC(n))=(u16)n; memcpy(CNAME(n),CNAME(last),20); }
    memset(CREC(last),0,CSIZE); H(CREC(last))=0xffff; memset(CNAME(last),0,20); H(b+NCHAN)=(u16)last;
    return (int)last;
}

/* ---- zones ---- */
static int member(const u8 *b,u32 z,u32 n){ const u8 *p=ZREC(z); for(u32 i=0;i<capped(CH(p+0x22),ED_MEMBERS);i++)if(CH(p+0x28+2*i)==n)return (int)i; return -1; }
int ed_zone_has(const u8 *b,unsigned z,unsigned n){ return z<nzone(b) && member(b,z,n)>=0; }
/* put (kind J_PUT) or take out (J_OUT) */
static int zone_member(u8 *b,Journal *j,u32 z,u32 n,u32 kind){
    if(z>=nzone(b) || n>=nchan(b))return ED_BAD;
    u8 *p=ZREC(z); u32 cnt=capped(H(p+0x22),ED_MEMBERS),in=kind==J_PUT; int r;
    if((member(b,z,n)>=0)==(int)in)return 0;
    if(in && cnt==ED_MEMBERS)return ED_FULL;
    if((r=jadd(b,j,kind,zone_ref(b,z),n,0)))return r;
    if(in){ H(p+0x28+2*cnt)=(u16)n; H(p+0x22)=(u16)(cnt+1); }
    else H(p+0x22)=(u16)renumber(p+0x28,cnt,n,n);
    return 0;
}
int ed_zone_put(u8 *b,Journal *j,unsigned z,unsigned n){ return zone_member(b,j,z,n,J_PUT); }
int ed_zone_out(u8 *b,Journal *j,unsigned z,unsigned n){ return zone_member(b,j,z,n,J_OUT); }
static void write_name(u8 *p,const u8 *name){ memset(p,0,32); memcpy(p,name,16); p[0x20]=(u8)len16(name); }
static int zone_new(u8 *b,Journal *j,const u8 *name){
    u32 z=nzone(b); int r;
    if(taken(b,name))return ED_EXISTS;
    if(z==ED_ZONES)return ED_FULL;
    if((r=jadd(b,j,J_ZNEW,0,0,name)))return r;
    memset(ZREC(z),0,ZSIZE); write_name(ZREC(z),name); H(ZREC(z)+0x24)=(u16)z; H(b+NZONE)=(u16)(z+1);
    return (int)z;
}
static int zone_rename(u8 *b,Journal *j,u32 z,const u8 *name){
    u8 *p=ZREC(z); u32 old=zone_ref(b,z); int r;
    if(same(p,name,16))return 0;
    if(taken(b,name))return ED_EXISTS;
    if((r=jadd(b,j,J_ZREN,old,0,name)))return r;
    write_name(p,name); if(!((note_z^old)>>8))note_z=zone_ref(b,z);
    return 0;
}
int ed_zone_new(u8 *b,Journal *j,const char *name){ u8 v[16]; return pad16(v,name,ED_NAME)?zone_new(b,j,v):ED_BAD; }
int ed_zone_name(u8 *b,Journal *j,unsigned z,const char *name){ u8 v[16]; return z<nzone(b) && pad16(v,name,ED_NAME)?zone_rename(b,j,z,v):ED_BAD; }
int ed_zone_delete(u8 *b,Journal *j,unsigned z){
    u32 cnt=nzone(b),cur=H(b+CURZONE); int r;
    if(z>=cnt || H(ZREC(z)+0x22))return ED_BAD;
    if(cnt<2)return ED_LAST;
    if((r=jadd(b,j,J_ZDEL,zone_ref(b,z),0,0)))return r;
    for(u32 i=z;i+1<cnt;i++){ memcpy(ZREC(i),ZREC(i+1),ZSIZE); H(ZREC(i)+0x24)=(u16)i; }
    memset(ZREC(cnt-1),0,ZSIZE); H(b+NZONE)=(u16)(cnt-1);
    if(cur>=z && cur)H(b+CURZONE)=(u16)(cur==z?0:cur-1);
    return 0;
}

/* ---- contacts: records never move; the list is linked through +0, the head is a record number. A value: id|kind<<24, name ---- */
/* write value v into record c; a free record is taken into the list */
static void contact_write(u8 *b,u32 c,const u8 *v){
    u8 *p=KREC(c);
    if(!contact_live(b,c)){
        u32 cnt=CH(b+NCONTACT),i=CH(b+HEAD);
        memset(p,0,24); H(p)=0xffff;
        if(!cnt)H(b+HEAD)=(u16)c;
        else{ for(u32 k=1;k<cnt && i-1u<ED_CONTACTS;k++)i=CH(KREC(i)); if(i-1u<ED_CONTACTS)H(KREC(i))=(u16)c; }
        H(b+NCONTACT)=(u16)(cnt+1);
    }
    memcpy(p+4,v,20); p[2]=(u8)len16(v+4);
}
/* c 0: a new one */
static int contact_put(u8 *b,Journal *j,u32 c,const u32 *v){
    u32 old=who(b,c); int r;
    if(contact_of(b,v[0],c))return ED_EXISTS;
    if(!c){ do c++; while(contact_live(b,c)); if(c>ED_CONTACTS || CH(b+NCONTACT)>=ED_CONTACTS)return ED_FULL; }
    else if(same(KREC(c)+4,(const u8*)v,20))return (int)c;
    if((r=jadd(b,j,J_CPUT,c,old,v)))return r;
    contact_write(b,c,(const u8*)v);
    return (int)c;
}
static int contact_take(u8 *b,Journal *j,u32 c,const char *name,u32 id,u32 kind){
    u32 v[5]={id|kind<<24};
    if(!pad16((u8*)(v+1),name,ED_CNAME) || (kind==ED_ALL?id!=0xffffff:(kind!=ED_PRIVATE && kind!=ED_GROUP) || id-1u>=ED_IDMAX))return ED_BAD;
    return contact_put(b,j,c,v);
}
int ed_contact_new(u8 *b,Journal *j,const char *name,u32 id,unsigned kind){ return contact_take(b,j,0,name,id,kind); }
int ed_contact_edit(u8 *b,Journal *j,unsigned c,const char *name,u32 id,unsigned kind){ return contact_live(b,c)?contact_take(b,j,c,name,id,kind):ED_BAD; }
int ed_contact_delete(u8 *b,Journal *j,unsigned c){
    int r; if(!contact_live(b,c))return ED_BAD;
    if((r=jadd(b,j,J_CDEL,c,who(b,c),0)))return r;
    u32 cnt=CH(b+NCONTACT),i=CH(b+HEAD),next=CH(KREC(c));
    if(i==c)H(b+HEAD)=(u16)((next-1u<ED_CONTACTS && cnt>1)?next:0);
    else for(u32 k=0;k<cnt && i-1u<ED_CONTACTS;k++){ u32 m=CH(KREC(i)); if(m==c){ H(KREC(i))=(u16)next; break; } i=m; }
    H(b+NCONTACT)=(u16)(cnt-1); memset(KREC(c),0,24);
    for(u32 n=0;n<nchan(b);n++)if(CH(CREC(n)+0x0c)==c)H(CREC(n)+0x0c)=0;
    for(u32 g=0;g<capped(CH(b+NGROUP),64);g++){ u8 *p=b+GROUPL+g*0x44; H(p)=(u16)renumber(p+4,capped(H(p),32),c,c); }
    for(u32 t=0;t<5;t++){ u8 *p=b+TOUCH+t*8; if(H(p)==c)W(p)=0; }
    return 0;
}

/* ---- check (for the tests on the computer) and replay ---- */
#ifndef __mips__
int ed_check(const u8 *b){
    u32 cnt=CH(b+NCHAN),nz=CH(b+NZONE),nk=CH(b+NCONTACT),seen=0,i=CH(b+HEAD);
    if(!cnt || cnt>ED_CHANNELS)return 1;
    for(u32 n=0;n<ED_CHANNELS;n++){
        const u8 *r=CREC(n);
        if(n>=cnt){ if(CH(r)!=0xffff)return 2; continue; }
        if(CH(r)!=n || r[2]<1 || r[2]>3 || !CW(r+4) || !CW(r+8))return 3;
        u32 k=CH(r+0x0c),g=CH(r+0x24); if(k && !contact_live(b,k))return 4;
        if(g>=cnt && g!=0xffff)return 5;
    }
    if(!nz || nz>ED_ZONES || CH(b+CURZONE)>=nz)return 6;
    for(u32 z=0;z<nz;z++){
        const u8 *p=ZREC(z); u32 m=CH(p+0x22);
        if(CH(p+0x24)!=z || m>ED_MEMBERS || p[0x20]>32)return 7;
        for(u32 k=0;k<m;k++){ u32 c=CH(p+0x28+2*k); if(c>=cnt || (u32)member(b,z,c)!=k)return 8; }
    }
    for(;i-1u<ED_CONTACTS && seen<nk;seen++){ if(!contact_live(b,i))return 9; i=CH(KREC(i)); }
    if(seen!=nk)return 10;
    for(u32 c=1;c<=ED_CONTACTS;c++)if(contact_live(b,c)){ seen--; if(KREC(c)[23])return 17; }           /* 16 characters: the old firmware's lookup 880d2b6c would run over its stack */
    if(seen)return 11;                                   /* a record outside the list */
    for(u32 g=0;g<capped(CH(b+NGROUP),64);g++){ const u8 *p=b+GROUPL+g*0x44; for(u32 k=0;k<capped(CH(p),32);k++)if(!contact_live(b,CH(p+4+2*k)))return 12; }
    for(u32 l=0;l<capped(CH(b+NSCAN),10);l++){
        const u8 *s=b+SCAN+l*0x50;
        for(u32 k=0;k<capped(s[1],16);k++)if(CH(s+0x30+2*k)>=cnt)return 13;
        for(u32 k=0;k<3;k++)if(s[k<2?2+k:8]==1 && CH(s+(k<2?4+2*k:10))>=cnt)return 14;
    }
    for(u32 l=0;l<capped(CH(b+NROAM),8);l++){ const u8 *p=b+ROAM+l*0x14; for(u32 k=0;k<capped(CH(p+2),8);k++)if(CH(p+4+2*k)>=cnt)return 15; }
    for(u32 a=0;a<8;a++){ u32 c=CH(b+ALARM+a*0x18+4); if(c>=cnt && c<0xfffe)return 16; }
    return 0;
}
#endif
void ed_forget(Journal *j){ memset(j,0,10); j->missed=j->from=0; }
int ed_changes(const Journal *j){
    int k=0; if(jstop(j)!=ED_BAD)for(u32 i=0;i<j->len;i+=jlen(j->d[i]))k+=j->d[i]<=J_DEL;
    return k;
}
void ed_note(const u8 *b,unsigned n,unsigned z){ note_c=key_of(b,n&1023); note_z=zone_ref(b,z&31); }
int ed_noted(const u8 *b,unsigned *z,unsigned *place){
    int n=find_chan(b,note_c,0),k=find_zone(b,note_z);
    if(n<0)n=0;
    if(k<0)k=0;
    *z=(unsigned)k; k=member(b,(u32)k,(u32)n); *place=k<0?0:(unsigned)k;
    return n;
}
void ed_seal(const u8 *b,Journal *j){ if(j->missed!=UNDECIDED)set(j->mark,4,mark(b)); }
/* One entry again; below 0: not possible. Over the block it was made on every entry fits. Over another one an entry whose thing is gone or whose new name is taken
   does nothing: nothing is ever removed to make room */
static int replay_one(u8 *b,Journal *j,const u8 *e){
    u32 v[8]={0},kind=e[0]; const u8 *f=jform[kind]; u32 a=get(e+1,f[0]),x=get(e+1+f[0],f[1]); int z=0,n;
    memcpy(v,e+1+f[0]+f[1],f[2]);
    if(kind>=J_CPUT){
        u32 c=!x?0:who(b,a)==x?a:contact_of(b,x,0);
        if(kind==J_CDEL)return ed_contact_delete(b,0,c);
        if(!c)c=contact_of(b,v[0],0);
        return x && !c?ED_BAD:contact_put(b,0,c,v);
    }
    if(kind==J_ZNEW)return zone_new(b,0,(const u8*)v);
    if(kind>J_DEL && (z=find_zone(b,a))<0)return z;
    if(kind==J_ZREN)return zone_rename(b,0,(u32)z,(const u8*)v);
    if(kind==J_ZDEL)return ed_zone_delete(b,0,(u32)z);
    n=kind==J_ADD?-1:find_chan(b,x,a>>5&7);
    if(n<0 && kind<J_DEL){
        n=find_chan(b,content_key((const u8*)v),0); if(n>=0)j->from=j->len;        /* it is there already, perhaps with a newer setting */
        else if(kind==J_ADD)n=(int)nchan(b);
        kind=J_SET;
    }
    if(n<0)return n;
    return kind<J_DEL?put(b,0,(u32)n,(const Con*)v,kind):kind==J_DEL?ed_delete(b,0,(u32)n):zone_member(b,0,(u32)z,(u32)n,kind);
}
int ed_apply(u8 *b,Journal *j){
    int done=0; j->missed=j->from=0; if(jstop(j))return ED_BAD;
    set(j->base,4,mark(b));
    for(u32 i=0;i<j->len;i+=jlen(j->d[i]))if(replay_one(b,j,j->d+i)<0){ j->missed++; j->from=j->len; }else done++;
    if(done)ed_seal(b,j);
    return done;
}
int ed_replay(u8 *b,Journal *j){
    u32 m=mark(b); int r; j->missed=0;
    if(jstop(j))return ED_BAD;
    if(!j->len){ set(j->base,4,m); return 0; }
    if(m==get(j->mark,4))return 0;
    if(m==get(j->base,4) && (r=ed_apply(b,j)))return r;
    j->missed=UNDECIDED; return ED_OTHER;
}
