/* Runs once, called by the ROM monitor. Starts Night through relocated copies of its own two start-up
   stages, so that our module is in place after Night's RAM copies and before its heap and scheduler exist.
   Nothing here writes to flash. Returns an error code to the monitor if anything looks unfamiliar.
   Built twice: stub.bin takes an image that fits into the loading places at once; stub2.bin (PIECES) takes a bigger one piece by piece, see the end. */
#include "start.h"
#include "slot.h"

#ifdef PIECES
#define LOADED PIECE_MAGIC
#define DOG_TIME W(0xa1a0200cu)        /* 24 bits, 32768 Hz */
#define DOG      W(0xa1a02008u)        /* 1 start, 10000 once more from the beginning */
#define TICKS    W(0xa1a02014u)        /* 16384 Hz */
#define COMMAND  W(0xa1a3f010u)        /* register 5 of the port: what the computer has sent last */
#define CONTEXT  0xa1c000a0u           /* as for the ROM: 255, function, stack, argument, result. Here the argument alone counts */
#else
#define LOADED PACKED_MAGIC
#endif
void bridge(u32 boot_arg);
/* CRC-32 of count blocks from a on, results at CRC_AT from place `out` on */
static void __attribute__((noinline)) crc(u32 at,u32 size,u32 count,u32 out){
    u32 tab[16];
    for(u32 i=0;i<16;i++){ u32 c=i; for(u32 k=0;k<4;k++)c=(c>>1)^(0xedb88320u&-(c&1)); tab[i]=c; }
    for(at=UNCACHED(at);count--;out++){
        u32 c=~0u;
        for(u32 a=0;a<size;a+=4,at+=4){
            c^=W(at);
            for(u32 i=0;i<8;i++)c=(c>>4)^tab[c&15];
        }
        W(UNCACHED(CRC_AT)+4*out)=~c;
    }
}
__attribute__((section(".start"),noinline)) u32 stub_entry(u32 cmd){
#ifdef PIECES
    if(cmd==0) return 0x53484411u;
#else
    if(cmd==0) return 0x53484401u;                     /* version query */
#endif
    if(!known()) return 0xe0000001u;                   /* not this Night. The word pair at 3FFF8 is not looked at: it may be ours, or damaged */
#ifndef PIECES
    if((cmd&255)==5){                                  /* trial of the part in the flash chip while the word pair is still blank or Night's: exactly what the boot code will do later. A cause above bit 8 plays a restart after a crash */
        W(0x820167b4u)=S1; W(0x820167b4u)=RESIDENT_AT;                     /* the boot code keeps the address it jumps to in this word, before the memory has been set up (88000038..8800004c): so does the trial */
        if(W(0x820167b4u)!=RESIDENT_AT) return 0xe0000007u;
        u32 c=1; for(u32 a=UNCACHED(RESIDENT_AT);a<UNCACHED(RESIDENT_AT)+RESIDENT_SUM;a+=4)c=(c<<1|c>>31)+W(a);
        if(c!=W(UNCACHED(RESIDENT_AT)+RESIDENT_SUM)) return 0xe0000006u;      /* still the old zeros, blank or damaged: its first instructions check nothing themselves */
        if(cmd>>8) W(0x81c000c8u)=cmd>>8;
        W(0xa1a3f010u)=1u<<16;
        if(W(0xa1a3f010u)&0xff) return 0xe0000004u;
        __asm__ volatile(".word 0xbc000000; nop; nop; nop");              /* nothing old in the instruction cache */
        ((void(*)(u32))W(0x820167b4u))(0);
    }
#endif
    if(relocate(S1,S1E,STAGE1_AT,S2,(u32)bridge)!=1) return 0xe0000003u;
    if(cmd==3){ crc(0x88000000u+CRC_FIRST,4096,CRC_COUNT,0); return 0x53484403u; }      /* every sector Night can write */
    if(cmd==4){                                        /* the image as it has arrived, per KB: the monitor needs 3.5 ms to read a word */
        u32 n=(IMAGE_END-IMAGE_AT)/1024,m=n+(TAIL_END-TAIL_AT)/1024;
        crc(IMAGE_AT,1024,n,0); crc(TAIL_AT,1024,m-n,n); crc(LOW_AT,1024,(LOW_END-LOW_AT)/1024,m);
        return 0x53484404u;
    }
    if(W(UNCACHED(IMAGE_AT))!=LOADED) return 0xe0000002u;
    if(cmd==1) return 0x53484402u;                     /* dry run: checks only */
#ifdef PIECES
    if(cmd!=2) return 0xe000000au;
#endif
    W(0xa1a3f010u)=1u<<16;                             /* drop the monitor's pending command */
    if(W(0xa1a3f010u)&0xff) return 0xe0000004u;
#ifdef PIECES
    DOG_TIME=60*32768; DOG=1;                          /* from here on nothing can hang for longer than a minute. Night's own start sets it again */
#endif
    ((void(*)(u32))STAGE1_AT)(0);
    return 0xe0000005u;
}
/* stream format: tools/pack.py */
typedef struct { volatile u8 *s; u32 bits,left; } In;
static u32 __attribute__((noinline)) byte(In *p){     /* the image lies in three parts, see map.h */
    u32 v=*p->s++;
    if(p->s==(volatile u8*)UNCACHED(IMAGE_END))p->s=(volatile u8*)UNCACHED(TAIL_AT);
    if(p->s==(volatile u8*)UNCACHED(TAIL_END))p->s=(volatile u8*)UNCACHED(LOW_AT);
    return v;
}
static u32 __attribute__((noinline)) bit(In *p){
    if(!p->left){ p->bits=byte(p); p->left=8; }
    return p->bits>>--p->left&1;
}
static u32 __attribute__((noinline)) gamma(In *p){
    u32 v=1;
    while(bit(p))v=v*2+bit(p);
    return v;
}
static void unpack(volatile u8 *s,volatile u8 *o,u32 size){
    volatile u8 *end=o+size; u32 back=0,n; In p={s,0,0};
    while(o<end){
        if(!bit(&p)){ *o++=(u8)byte(&p); continue; }
        if(bit(&p))n=gamma(&p);
        else{ back=(gamma(&p)-1)<<8; back+=byte(&p)+1; n=gamma(&p)+1; }
        for(;n && o<end;n--,o++)*o=o[-(int)back];
    }
}
/* called by stage 1 in place of stage 2: PSRAM is up, nothing of Night's application has run yet */
#ifndef PIECES
void bridge(u32 boot_arg){
    volatile u32 *s=(volatile u32*)UNCACHED(IMAGE_AT),*d=(volatile u32*)UNCACHED(MODULE_AT);
    u32 n=s[1]/4,i,c=0;
    unpack((volatile u8*)(s+3),(volatile u8*)d,s[1]);
    for(i=0;i<n;i++) c=(c<<1|c>>31)+d[i];              /* image header: magic, sysinit, image bytes, bss end, shadow_install */
    if(c!=s[2] || d[0]!=MODULE_MAGIC || d[2]!=n*4){ event(EV_BRIDGE|0xffff); for(;;); }
    for(;i<(d[3]-MODULE_AT)/4;i++) d[i]=0;
    d[5]=1;                                            /* it came over the cable: it may talk there without being asked */
    u32 hits=relocate(S2,S2E,STAGE2_AT,SYSINIT,d[1]),bad=((u32(*)(void))d[4])();
    if(hits!=2 || bad){
        event(EV_BRIDGE|hits<<8|bad);                  /* stop before Night can run without the flash shadow */
        for(;;);
    }
    ((void(*)(u32))STAGE2_AT)(boot_arg);
    for(;;);
}
#else
/* The image comes in pieces, because the loading places have to be emptied into the PSRAM in between, and only Night's first stage switches that on. After it the monitor of the ROM is of no use any
   more: when it is left, or gets no command for a while, it jumps to 88000010 without a reset, and the first stage would stop the clock that the chip is running on. So this loop takes its place and
   answers the same commands with the same events. The port reads and writes memory by itself. The only ways out are the start and a reset of the chip. */
static void __attribute__((noreturn)) restart(void){
    u32 t=TICKS; while(TICKS-t<328);                   /* 20 ms: the last event has to leave the port */
    for(;;){ W(0xa1a00000u)=0xa50001u; W(0xa1a00004u)=0x80000000u; }      /* as Night's second stage does it. Its reset function at 82021260 is not in its place yet */
}
/* head of a piece: magic, its end, sum over the image from the beginning to this end, its beginning; then the stream, which may refer to all pieces before it */
static u32 __attribute__((noinline)) piece(u32 last){
    volatile u32 *s=(volatile u32*)UNCACHED(IMAGE_AT),*d=(volatile u32*)UNCACHED(MODULE_AT); u32 end=s[1];
    if(s[0]!=PIECE_MAGIC || end>SHADOW_AT-MODULE_AT || (end&3) || s[3]>=end) return 0xe0000002u;
    if(!last) unpack((volatile u8*)(s+4),(volatile u8*)d+s[3],end-s[3]);
    if(sum((u32)d,(u32)d+end)!=s[2]) return 0xe0000008u;
    if(last && (d[0]!=MODULE_MAGIC || d[2]!=end)) return 0xe0000009u;      /* a piece is missing at the end */
    return 0x53484406u;
}
void bridge(u32 boot_arg){
    volatile u32 *d=(volatile u32*)UNCACHED(MODULE_AT); u32 sr,t=TICKS;
    __asm__ volatile("mfc0 %0,$12; nop; nop":"=r"(sr));
    __asm__ volatile("mtc0 %0,$12; nop; nop; nop"::"r"(sr&~1u));       /* the ROM may have left its USB part switched on; nobody needs an interrupt here */
    event(EV_PIECES);
    for(;;){
        u32 c=COMMAND&255,cmd,r;
        if(!c){ if(TICKS-t>30*16384) restart(); continue; }      /* the ROM's own time */
        COMMAND=1u<<16; W(0xa1a3f018u)=1; DOG=0x10000; t=TICKS;
        if(c==0xfe){ event(0xff000003u); restart(); }
        if(c!=0xff){ event(c==0xfd?0xff000001u:0xff000002u); continue; }
        event(0xff000004u); cmd=W(CONTEXT+12);
        if(cmd==6 || cmd==7){                          /* 6: unpack what has been loaded; 7: the start, the last piece still lies there */
            r=piece(cmd-6);
            if(cmd==7 && r==0x53484406u) break;
        }else r=cmd==2?0xe000000au:stub_entry(cmd);    /* not the first stage once more */
        W(CONTEXT+16)=r; event(0xff000005u); t=TICKS;
    }
    __asm__ volatile("mtc0 %0,$12; nop; nop; nop"::"r"(sr));
    for(u32 i=d[2]/4;i<(d[3]-MODULE_AT)/4;i++) d[i]=0;
    d[5]=1;                                            /* as above */
    u32 hits=relocate(S2,S2E,STAGE2_AT,SYSINIT,d[1]),bad=((u32(*)(void))d[4])();
    if(hits!=2 || bad){ event(EV_BRIDGE|hits<<8|bad); restart(); }
    ((void(*)(u32))STAGE2_AT)(boot_arg);
    restart();
}
#endif
