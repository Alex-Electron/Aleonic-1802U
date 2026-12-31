/* Shared by the RAM start (stub.c) and by the part in the flash chip (resident.c): how Night is started with our module inside. */
#include "map.h"
typedef unsigned u32; typedef unsigned char u8;
#define W(a) (*(volatile u32*)(a))
#define S1 0x88040010u
#define S1E 0x880404f8u
#define S2 0x88040a00u
#define S2E 0x88040db8u
#define SYSINIT 0x8807f780u
/* the port ignores an event while the previous one is pending; bit 0 reads 1 when it is free */
static void event(u32 v){ for(u32 n=0;n<20000 && !(W(0xa1a3f008u)&1);n++); W(0xa1a3f008u)=v; }
/* copy [src,end) to run at dst; internal jumps follow the copy, `from` calls are sent to `to` */
static u32 __attribute__((noinline)) relocate(u32 src,u32 end,u32 dst,u32 from,u32 to){
    u32 hits=0;
    for(u32 a=src;a<end;a+=4){
        u32 w=W(a),op=w>>26,t=(a&0xf0000000u)|(w<<6>>4);
        if(op==2||op==3||op==0x1d){
            if(t==from){ w=0x0c000000u|(to<<4>>6); hits++; }
            else if(op!=0x1d && t>=src && t<end) w=(op<<26)|((t-src+dst)<<4>>6);
        }
        W(UNCACHED(dst)+a-src)=w;
    }
    return hits;
}
/* the first two stages and three places the module relies on, exactly as in Night V002.13 */
static u32 __attribute__((noinline)) sum(u32 a,u32 end){ u32 c=0; for(;a<end;a+=4)c=(c<<1|c>>31)+W(a); return c; }
static int known(void){ return sum(S1,S1E)==0xaab32b0fu && sum(S2,S2E)==0x24f0ed12u && W(0x880754e8u)==0x37377473u && W(0x880f7fb0u)==0xd00668a0u && W(0x8809ea8cu)==0x740163fbu; }
