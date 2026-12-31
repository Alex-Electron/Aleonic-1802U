/* The settings volume of the flash chip, only read, through the window of the processor. Recipe: atlas/frontend_cal.md 2, tried on the computer with nv.py. Blocks of 4 KB, in each up to seven pages of 512 bytes with their numbers
   and sums; page 0 is the head of the volume, from page 9 on lie the pieces of the files: state, file, number of the piece, sum, 496 bytes. Not one word of the flash controller is touched */
#include "own.h"
#include "app/mod/night.h"
#define FLASH(a) W(0xa8000000u+(a))
#define FIRST 0x3a0000u
#define LAST  0x3fc000u
#define PART  0x1f0u
/* Physical addresses are 512-byte aligned. Store page numbers. */
_Static_assert(LAST/512u<=65535u,"page index");
static u16 at_page[448];
static u32 crc(u32 a,u32 n){ u32 c=0; for(u32 i=0;i<n;i+=4){ c^=FLASH(a+i); for(u32 k=0;k<32;k++)c=c>>1^(c&1?0xedb88320u:0); } return c; }
static int volume(void){                               /* where the newest of each page lies */
    /* Only needed while indexing the volume at boot. */
    u32 n=0,age[448];
    for(u32 p=0;p<448;p++)at_page[p]=0;
    for(u32 b=FIRST;b<LAST;b+=4096){
        u32 s=FLASH(b+4); feed(); if(FLASH(b)!=0xbabefaceu || FLASH(b+0x20)!=0x4152564eu || (FLASH(b+0x24)&0xff)!=0x4d || (s!=0xcafe0000u && s!=0xcafeb000u && s!=0xca000000u))continue;
        for(u32 i=0;i<7;i++){
            u32 d=b+0x44+16*i,v=FLASH(d),p=v>>16,a=b+512*(i+1); if((v&0xffff)!=0xff00 || p>=448)continue;
            u32 t=FLASH(d+4); if(at_page[p]){ if(t==age[p])return 0; if(t<age[p])continue; }
            if(crc(a,512)!=FLASH(d+12))return 0;
            at_page[p]=(u16)(a>>9); age[p]=t; n++;
        }
    }
    return n>9 && at_page[0] && FLASH((u32)at_page[0]<<9)==0xaacc1122u;
}
static u32 file(u32 id,u32 from,u32 *to,u32 n){        /* words from..from+n of a file; returns how many of them were found */
    u32 got=0; for(u32 p=9;p<448;p++){
        u32 a=(u32)at_page[p]<<9; if(!a || FLASH(a)!=8 || FLASH(a+4)!=id)continue;
        u32 w=FLASH(a+8)*(PART/4); if(w>=from+n || w+PART/4<=from)continue;
        if(crc(a+16,PART)!=FLASH(a+12))return 0;
        for(u32 i=0;i<PART/4;i++)if(w+i>=from && w+i<from+n){ to[w+i-from]=FLASH(a+16+4*i); got++; }
        feed();
    }
    return got;
}
#ifdef OWN_TX
/* strength of the transmitter from the calibration of this radio, only read (atlas/frontend_cal.md 2, 4; field table frontend_cal.tsv). A record that makes no sense closes the transmitter for good */
static u32 bands[21][9]; static u32 band_n; int tx_early=1500; u32 tx_bits=0x1e;      /* DMR: the burst is keyed so many us earlier than the first bit, and so many bits it lies back in its field (8808ec24): a pair */
static void tune_load(void){
    u32 w[2]; band_n=0; if(file(2,0,w,2)!=2 || w[0]!=0x54554e46u)return; u32 n=w[1]&0xffff; if(!n || n>21)return;
    for(u32 k=0;k<n;k++){
        u32 m,*r=bands[k]; if(file(2,0x52+k,&m,1)!=1 || m!=0x54554e47u+k || file(2,0x67+0x56*k,r,9)!=9 || r[0]<130000000u || r[0]>600000000u || (k && r[0]<=bands[k-1][0]))return;
        for(u32 i=0;i<3;i++){ const u8 *b=(const u8*)r; u32 c=*(const u16*)(b+8+2*i); if(4*c+15>=1028)return; }
    }
    if(file(2,0x14,w,1)==1){ int e=(int16_t)(w[0]>>16); u32 b=w[0]&255; if(e>=0 && e<=4000 && b<=64){ tx_early=e; tx_bits=b; } }
    band_n=n;
}
/* p: the power of the screens: 0 low, 1 mid, 2 high, 3..173 = ramp 1..171 with the amplifier as for low. The nearest band, from 400 MHz up only those from 400 on (880cc71c) */
static int band_power(u32 hz,u32 p,u32 *ramp,u32 *amp){
    u32 k=0,best=0,far=~0u; if(!band_n || p>173)return 0;
    if(hz>=400000000u){ while(k<band_n && bands[k][0]<400000000u)k++; if(k==band_n)k=0; }
    for(;k<band_n;k++){ u32 f=bands[k][0],d=f>hz?f-hz:hz-f; if(d<far){ far=d; best=k; } }
    const u8 *b=(const u8*)bands[best]; const u16 *c=(const u16*)(b+8);
    u32 low=4*c[2]+(b[0x21]&15),mid=4*c[1]+(b[0x20]>>4),high=4*c[0]+(b[0x20]&15);
    *ramp=p==0?low:p==1?mid:p==2?high:p-2; *amp=(p==1?b[0x18]:p==2?b[0x15]:b[0x14])&63; return 1;
}
/* HIGH levelled to about 4.8 W from 290 to 480 MHz (the owner's wish, measured at the dummy load on 25.12.2026, TX-PLAN.md): strength in % of that of the band 423, straight lines between the points, the amplifier code of that band
   everywhere. The maker takes HIGH back above 458 MHz (2.9 W at 470); nothing here is stronger than what the maker himself uses in band 423. Below 290 MHz as before. The calibration in the flash stays as it is */
static const struct { u16 mhz; u8 share; } even[]={{290,100},{294,100},{300,88},{350,85},{400,88},{433,95},{446,95},{470,100},{550,100}};
/* LOW and the steps below it, so that their watts are right on other frequencies too: steps of the ramp to be added at 1 W (ramp 130) and at 3 W (LOW), from weak.py, those at 1 W corrected by readings at 0.5 W (446, 470).
   Between the two ramps and between the frequencies straight lines; below 1 W the first number, fading out towards MIN, which stays ramp 1. The amplifier code is that of LOW. MID does not get here from the menu */
static const struct { u16 mhz; signed char one,three; } same[]={{290,-29,-25},{300,-29,-25},{350,2,-1},{400,0,-2},{433,0,0},{446,5,6},{470,12,11},{480,11,9},{500,2,7},{550,2,7}};
static int weak_power(u32 hz,u32 p,u32 *ramp,u32 *amp){
    enum { M=sizeof same/sizeof*same }; if(!band_power(hz,p,ramp,amp))return 0; if(p==1 || hz<290000000u)return 1;
    int k=(int)(hz/1000u),i=1; while(i<M-1 && k>same[i].mhz*1000)i++;
    int a=same[i-1].mhz*1000,w=same[i].mhz*1000-a,x=k-a>w?w:k-a,one=same[i-1].one*16+(same[i].one-same[i-1].one)*16*x/w,three=same[i-1].three*16+(same[i].three-same[i-1].three)*16*x/w;      /* sixteenths */
    u32 r,q; if(!band_power(hz,0,&r,&q))return 0; int low=(int)r,s=(int)*ramp,d=s>=low?three:s>=130 && low>130?one+(three-one)*(s-130)/(low-130):s>=100?one:one*s/100;
    s+=(d+(d<0?-8:8))/16; *ramp=(u32)(s<1?1:s); return 1;
}
int tune_power(u32 hz,u32 p,u32 *ramp,u32 *amp){
    enum { N=sizeof even/sizeof*even }; if(p==175){ if(hz>=290000000u && hz<=450000000u)return band_power(423125000u,2,ramp,amp); p=2; }      /* MAX: the strongest the maker uses, nothing taken away */
    if(p!=2)return weak_power(hz,p,ramp,amp); if(hz<290000000u)return band_power(hz,p,ramp,amp);
    if(!band_power(423125000u,2,ramp,amp))return 0;
    u32 k=hz/1000u,i=1; while(i<N-1 && k>even[i].mhz*1000u)i++;
    u32 a=even[i-1].mhz*1000u,b=even[i].mhz*1000u,x=k>b?b:k,s=even[i-1].share*(b-x)+even[i].share*(x-a);
    *ramp=(*ramp*(s/10u)/((b-a)/10u)+50u)/100u; return 1;
}
/* A pair somebody wants to try at the dummy load, only by an order over the cable, for one transmission: strength up to 30 % above the strongest HIGH of the maker, code between his HIGH and his LOW.
   Above his HIGH only with the owner's word for every step (feeling for the end of what the amplifier gives, 25.12.2026) */
FAR int tune_try(u32 ramp,u32 amp){
    u32 top=0,lo=63,hi=0; for(u32 k=0;k<band_n;k++)if(bands[k][0]>=400000000u)for(u32 p=0;p<3;p+=2){ u32 r,a; if(!band_power(bands[k][0],p,&r,&a))return 0; if(p && r>top)top=r; if(a<lo)lo=a; if(a>hi)hi=a; }
    return ramp && ramp<=top*13/10 && ramp<1028 && amp>=lo && amp<=hi;
}
#endif
/* 1: channels, zones, contacts and the two ends of the battery are there */
int nv_load(void){
    u32 *c=(u32*)CPS,b[2]; if(!volume())return 0;
    if(file(3,0,c,CPS_SIZE/4)!=CPS_SIZE/4){ for(u32 i=0;i<CPS_SIZE/4;i++)c[i]=0; return 0; }
    MEM32(0x82023fc8u)=c[0xb0/4]&0xffffffu;            /* own DMR number, CPS+0xB0. The start wipes 82023FC8, and only Night used to copy it, so PTT said NO DMR ID */
    if(file(2,0x11,b,2)==2){ MEM32(0x82062620u)=b[0]&0xffff; MEM32(0x82062624u)=b[0]>>16; }       /* +44 full, +46 empty: nothing else of the calibration is read here */
#ifdef OWN_TX
    tune_load();
#endif
    return 1;
}
