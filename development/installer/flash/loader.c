/* The own firmware out of the flash chip, without the second stage of Night. Lies in a slot as a "module": the start part (boot/resident.c) copies it to MODULE_AT, checks its sum and calls load().
   Behind this code lies own.bin; the big part lies in the free area at BODY1_AT (+ optional BODY2_AT) and is taken over by the program itself (main.c, FROM_FLASH). Night's first stage has run: clock and big memory are on, the watchdog has 6 s.
   Anything wrong: back with a number, then Night starts alone. Nothing is written into the chip here */
#include "../boot/map.h"
#include "body.h"                                      /* made by tools/own.py: BODY1_AT BODY1_WORDS BODY2_AT BODY2_WORDS BODY_CRC BODY_SUM OWN_WORDS LOADED_AT */
typedef unsigned u32;
#define W(a) (*(volatile u32*)(a))
#define OWN 0xa1c08000u
extern const u32 own[]; extern char image_size[],bss_end[];
static u32 load(void);
__attribute__((section(".header"),used)) const void *const header[5]={(void*)MODULE_MAGIC,(void*)load,image_size,bss_end,(void*)load};
static u32 __attribute__((noinline)) crc(u32 c,u32 a,u32 n){
    u32 tab[16]; c=~c; for(u32 i=0;i<16;i++){ u32 k=i; for(u32 b=0;b<4;b++)k=(k>>1)^(0xedb88320u&-(k&1)); tab[i]=k; }
    for(u32 e=a+4*n;a<e;a+=4){ c^=W(a); for(u32 i=0;i<8;i++)c=(c>>4)^tab[c&15]; }
    return ~c;
}
static void event(u32 v){ for(u32 n=0;n<20000 && !(W(0xa1a3f008u)&1);n++); W(0xa1a3f008u)=v; }
static u32 load(void){
    const volatile u32 *s=(const volatile u32*)UNCACHED((u32)own);
    event(0x5d000200u);
    u32 c=crc(0,0xa8000000u+BODY1_AT,BODY1_WORDS);
    if(BODY2_WORDS)c=crc(c,0xa8000000u+BODY2_AT,BODY2_WORDS);
    if(c!=BODY_CRC){ event(0x5d000201u); return 1; }
    __asm__ volatile("mtc0 $0,$12; nop; nop; nop"); W(0xa1a0100cu)=~0u;                  /* no interrupt any more */
    for(u32 i=0;i<OWN_WORDS;i++)W(OWN+4*i)=s[i];
    for(u32 i=0;i<OWN_WORDS;i++)if(W(OWN+4*i)!=s[i]){ event(0x5d000202u); return 2; }
    W(LOADED_AT+4)=0xa8000000u+BODY1_AT;
    W(LOADED_AT+8)=BODY1_WORDS;
    W(LOADED_AT+12)=BODY_SUM;
    W(LOADED_AT+16)=BODY2_WORDS?(0xa8000000u+BODY2_AT):0u;
    W(LOADED_AT+20)=BODY2_WORDS;
    W(LOADED_AT)=0x48534c46u;
    event(0x5d000203u);
    __asm__ volatile(".word 0xbc000000; nop; nop; nop"); ((void(*)(void))0x81c08000u)();
    return 3;
}
