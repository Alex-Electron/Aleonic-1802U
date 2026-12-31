/* Reads the flash chip out over the cable. Called by the ROM monitor, returns to it; it only reads.
   The monitor itself needs 3.5 ms for a word, an hour for the chip. Here every word goes out as an event of the host port, as fast as the cable takes them: two minutes.
   For every sector: SECTOR|number, its 1024 words, its CRC-32 from a second reading. */
#include "map.h"
typedef unsigned u32;
#define W(a) (*(volatile u32*)(a))
#define SECTOR 0x5ec70000u
static int send(u32 v){ u32 n=0; for(;!(W(0xa1a3f008u)&1);n++)if(n>400000)return 0; W(0xa1a3f008u)=v; return 1; }      /* bit 0: the port is free */
__attribute__((section(".start"),noinline)) u32 stub_entry(u32 arg){               /* first sector | number of sectors << 12 */
    u32 tab[16],s=arg&0xfff,n=arg>>12,k; for(u32 i=0;i<16;i++){ k=i; for(u32 b=0;b<4;b++)k=(k>>1)^(0xedb88320u&-(k&1)); tab[i]=k; }
    if(!n || s+n>1024)return 0xe0000001u;
    for(;n;n--,s++){
        u32 a=0xa8000000u+s*4096,c=~0u;
        if(!send(SECTOR|s))return 0xe0000002u;
        for(k=0;k<4096;k+=4)if(!send(W(a+k)))return 0xe0000002u;
        for(k=0;k<4096;k+=4){ c^=W(a+k); for(u32 i=0;i<8;i++)c=(c>>4)^tab[c&15]; }
        if(!send(~c))return 0xe0000002u;
    }
    return 0x53484406u;
}
