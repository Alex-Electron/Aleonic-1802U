/* Bursts of DMR as they go out, 33 bytes each, highest bit first (ETSI TS 102 361-1). No hardware here.
   air_data: 12 bytes with BPTC(196,96) and slot type; air_voice: 216 bits of speech with the sync word or the call written in small pieces; message(): a text as a chain of bursts.
   Compared bit by bit with the generator in check.py */
#ifndef ALEONIC_AIR_H
#define ALEONIC_AIR_H
#include <stdint.h>
enum { AIR_BYTES=33, AIR_HEAD=1, AIR_END=2, AIR_CSBK=3, AIR_DATA=6, AIR_HALF=7 };      /* kinds of a data burst */
enum { SYNC_REPEATER, SYNC_SELF };                      /* whose sync word: a call through a repeater is sent with the one of a radio as well, the first is only for a hotspot */
typedef struct { uint16_t row[8]; } AirCall;
void air_data(uint8_t o[AIR_BYTES],const uint8_t in[12],int cc,int kind,int self),air_call(AirCall *c,const uint8_t lc[9]),air_voice(uint8_t o[AIR_BYTES],const uint8_t speech[27],const AirCall *call,int n,int cc,int self),air_full(uint8_t o[12],const uint8_t lc[9],int kind),air_ta(AirCall ta[3],const char *text,int *nblocks);
/* the short burst that wakes a repeater (BS_Dwn_Act), whichever it is */
void air_wake(uint8_t o[AIR_BYTES],uint32_t from,int cc);
#ifndef AIR_NAMES                                     /* only the names for the others */
static inline void air_put(uint8_t *b,int at,int v){ if(v)b[at>>3]|=(uint8_t)(128>>(at&7)); else b[at>>3]&=(uint8_t)~(128>>(at&7)); }
static inline int air_get(const uint8_t *b,int at){ return b[at>>3]>>(7-(at&7))&1; }
static inline int odd(uint32_t v){ v^=v>>16; v^=v>>8; v^=v>>4; v^=v>>2; v^=v>>1; return (int)(v&1); }
static void sync_word(uint8_t *o,int voice,int self){
    static const uint8_t w[4][6]={{0xdf,0xf5,0x7d,0x75,0xdf,0x5d},{0x75,0x5f,0xd7,0xdf,0x75,0xf7},{0xd5,0xd7,0xf7,0x7f,0xd7,0x57},{0x7f,0x7d,0x5d,0xd5,0x7d,0xfd}};
    const uint8_t *s=w[(self?2:0)|(voice?1:0)]; for(int i=0;i<48;i++)air_put(o,108+i,air_get(s,i));
}
/* parity of a word whose first information bit is bit n-1: masks of the bits that count */
static const uint16_t row15[4]={0x7ac,0x3d6,0x1eb,0x759},row16[5]={0x7ac,0x3d6,0x1eb,0x759,0x537};
static const uint16_t col13[4]={0x1ac,0x1d6,0x1eb,0x159};
void air_data(uint8_t o[AIR_BYTES],const uint8_t in[12],int cc,int kind,int self){
    uint16_t m[13]; int at=0; for(int i=0;i<AIR_BYTES;i++)o[i]=0;
    for(int r=0;r<9;r++){ uint32_t v=0,p=0; for(int i=r?0:3;i<11;i++)v|=(uint32_t)air_get(in,at++)<<(10-i); for(int k=0;k<4;k++)p=p<<1|(uint32_t)odd(v&row15[k]); m[r]=(uint16_t)(v<<4|p); }
    for(int k=0;k<4;k++){ uint32_t v=0; for(int r=0;r<9;r++)if(col13[k]>>(8-r)&1)v^=m[r]; m[9+k]=(uint16_t)v; }
    for(int i=1;i<196;i++){ int p=i*181%196,r=(i-1)/15,c=(i-1)%15; air_put(o,p<98?p:p+68,m[r]>>(14-c)&1); }
    static const uint16_t golay[8]={0x3da,0xd99,0x6cd,0x367,0xdc6,0xa97,0x93e,0x8eb}; uint32_t t=(uint32_t)((cc&15)<<4|(kind&15)),c=0; for(int i=0;i<8;i++)if(t>>(7-i)&1)c^=golay[i];
    t=t<<12|c; for(int i=0;i<10;i++){ air_put(o,98+i,t>>(19-i)&1); air_put(o,156+i,t>>(9-i)&1); } sync_word(o,0,self);
}
/* Speech: burst 0 to 5 of a superframe. call: 9 bytes of the call (kind, maker, options, to, from), spread over bursts 1 to 4 */
void air_call(AirCall *c,const uint8_t lc[9]){
    unsigned sum=0; int at=0; for(int i=0;i<9;i++)sum+=lc[i]; sum%=31; c->row[7]=0;
    for(int r=0;r<7;r++){
        uint32_t v=0; int n=r<2?11:10; for(int i=0;i<n;i++)v|=(uint32_t)air_get(lc,at++)<<(10-i); if(r>1)v|=sum>>(6-r)&1;
        uint32_t p=0; for(int k=0;k<5;k++)p=p<<1|(uint32_t)odd(v&row16[k]); c->row[r]=(uint16_t)(v<<5|p); c->row[7]^=c->row[r];
    }
}
void air_ta(AirCall ta[3],const char *text,int *nblocks){
    int len=0; while(len<16 && text[len])len++;
    if(!len){ *nblocks=0; return; }
    int nb=len<=6?1:len<=13?2:3; *nblocks=nb;
    for(int b=0;b<nb;b++){
        uint8_t lc[12] __attribute__((aligned(4)))={0}; lc[0]=(uint8_t)(4+b);
        if(b==0){
            lc[2]=(uint8_t)(0x40u|((len&31)<<1));
            for(int i=0;i<6 && i<len;i++)lc[3+i]=(uint8_t)text[i];
        }else{
            int off=b==1?6:13;
            for(int i=0;i<7 && off+i<len;i++)lc[2+i]=(uint8_t)text[off+i];
        }
        air_call(&ta[b],lc);
    }
}
void air_voice(uint8_t o[AIR_BYTES],const uint8_t speech[27],const AirCall *call,int n,int cc,int self){
    for(int i=0;i<108;i++){ air_put(o,i,air_get(speech,i)); air_put(o,156+i,air_get(speech,108+i)); }
    if(!n){ sync_word(o,1,self); return; }
    static const uint16_t qr[7]={0x804f,0x411e,0x21b7,0x11e2,0x09c9,0x04e5,0x0273}; static const uint8_t piece[6]={0,1,3,3,2,0};      /* first, two in the middle, last, single */
    uint32_t v=(uint32_t)((cc&15)<<3|piece[n]),w=0; for(int i=0;i<7;i++)if(v>>(6-i)&1)w^=qr[i];
    for(int i=0;i<8;i++){ air_put(o,108+i,w>>(15-i)&1); air_put(o,148+i,w>>(7-i)&1); }
    for(int i=0;i<32;i++){ int k=32*(n-1)+i; air_put(o,116+i,n<5 && (call->row[k&7]>>(15-(k>>3))&1)); }
}
/* Reed-Solomon (12,9) of the call in its first and last burst */
static uint8_t gf(uint8_t a,uint8_t b){ unsigned r=0,x=a; for(;b;b>>=1){ if(b&1)r^=x; x<<=1; if(x&256)x^=0x11d; } return (uint8_t)r; }
void air_full(uint8_t o[12],const uint8_t lc[9],int kind){
    uint8_t r[12]; for(int i=0;i<12;i++)r[i]=i<9?lc[i]:0;
    for(int i=0;i<9;i++){ uint8_t f=r[i]; r[i+1]^=gf(f,14); r[i+2]^=gf(f,56); r[i+3]^=gf(f,64); }
    for(int i=0;i<12;i++)o[i]=i<9?lc[i]:(uint8_t)(r[i]^(kind==AIR_HEAD?0x96:0x99));
}
static uint16_t crc_ccitt(const uint8_t *d,int n){ uint32_t r=0; for(int i=0;i<n;i++){ r^=(uint32_t)d[i]<<8; for(int k=0;k<8;k++)r=(r<<1^(r&0x8000?0x1021:0))&0xffff; } return (uint16_t)(r^0xffff); }
static void close12(uint8_t b[12],uint32_t mask){ uint32_t c=crc_ccitt(b,10)^mask; b[10]=(uint8_t)(c>>8); b[11]=(uint8_t)c; }
void air_wake(uint8_t o[AIR_BYTES],uint32_t from,int cc){ uint8_t b[12]={0xb8,0,0,0,0xff,0xff,0xff,(uint8_t)(from>>16),(uint8_t)(from>>8),(uint8_t)from,0,0}; close12(b,0xa5a5); air_data(o,b,cc,AIR_CSBK,1); }
/* A text as a defined packet in UDP/IP, half rate, without answer: the way of most radios (kind "dmr" of the generator). out: MSG_BURSTS lines of 12 bytes and their kinds. Returns how many, 0: too long.
   wake: so many short announcements in front, for radios that scan */
enum { MSG_LETTERS=120, MSG_BLOCKS=24, MSG_BURSTS=1+MSG_BLOCKS+8 };
int message(uint8_t out[][12],uint8_t *kinds,const uint16_t *text,int n,uint32_t to,uint32_t from,int one,int wake){
    static uint8_t p[12*MSG_BLOCKS]; if(n<1 || n>MSG_LETTERS || wake<0 || wake>8)return 0;
    int body=2*n+4,all=28+body,blocks=(all+4+11)/12,pad=blocks*12-4-all,k=0; if(blocks>MSG_BLOCKS)return 0;
    for(unsigned i=0;i<sizeof p;i++)p[i]=0;
    static const uint8_t ip[]={0x45,0,0,0,0,1,0,0,0x40,0x11}; for(unsigned i=0;i<sizeof ip;i++)p[i]=ip[i];
    p[2]=(uint8_t)(all>>8); p[3]=(uint8_t)all; p[12]=10; p[13]=(uint8_t)(from>>16); p[14]=(uint8_t)(from>>8); p[15]=(uint8_t)from; p[16]=one?10:225; p[17]=(uint8_t)(to>>16); p[18]=(uint8_t)(to>>8); p[19]=(uint8_t)to;
    uint32_t s=0; for(int i=0;i<20;i+=2)s+=(uint32_t)p[i]<<8|p[i+1]; s=(s&0xffff)+(s>>16); s=(s&0xffff)+(s>>16); s^=0xffff; p[10]=(uint8_t)(s>>8); p[11]=(uint8_t)s;
    p[20]=p[22]=5016>>8; p[21]=p[23]=(uint8_t)5016; p[24]=(uint8_t)((8+body)>>8); p[25]=(uint8_t)(8+body); p[29]=13; p[31]=10;
    for(int i=0;i<n;i++){ p[32+2*i]=(uint8_t)(text[i]>>8); p[33+2*i]=(uint8_t)text[i]; }
    uint32_t r=0; int end=12*blocks-4; for(int i=0;i<end;i++){ r^=(uint32_t)p[i^1]<<24; for(int b=0;b<8;b++)r=r<<1^(r>>31?0x04c11db7u:0); } for(int i=0;i<4;i++)p[end+i]=(uint8_t)(r>>8*i);
    uint8_t a[6]={(uint8_t)(to>>16),(uint8_t)(to>>8),(uint8_t)to,(uint8_t)(from>>16),(uint8_t)(from>>8),(uint8_t)from};
    for(int i=0;i<wake;i++,k++){ uint8_t *b=out[k]; b[0]=0xbd; b[1]=0; b[2]=one?0x80:0xc0; b[3]=(uint8_t)(wake-1-i+1+blocks); for(int j=0;j<6;j++)b[4+j]=a[j]; close12(b,0xa5a5); kinds[k]=AIR_CSBK; }
    { uint8_t *b=out[k]; b[0]=(uint8_t)((one?0:0x80)|(pad&16)|2); b[1]=(uint8_t)(0x40|(pad&15)); for(int j=0;j<6;j++)b[2+j]=a[j]; b[8]=(uint8_t)(0x80|blocks); b[9]=0; close12(b,0xcccc); kinds[k++]=AIR_DATA; }
    for(int i=0;i<blocks;i++,k++){ for(int j=0;j<12;j++)out[k][j]=p[12*i+j]; kinds[k]=AIR_HALF; }
    return k;
}
#endif
#endif
