/* The part that stays in the flash chip. The boot code at 88000010 jumps here because the word pair at 0x3FFF8 names this place.
   It runs from the chip itself, so it sends no command to it. It waits for nothing without a limit, and whatever it finds, a firmware starts.
   The request for the ROM's monitor, a hang, the held key and everything that looks unfamiliar are decided before anything is changed: then Night starts at its own first instruction, with the
   ROM's stack and status, as if nothing had been installed. Only the restart after an assertion and a switched-off knob are decided later, because the word that
   belongs to them lies in the PSRAM; then Night's own second stage goes on. */
#include "start.h"
#include "slot.h"
#define ROM_CAUSE  W(0x81c000c8u)      /* the ROM saves the reset cause here (81e000bc) and clears the register A1A000A0 (81e000d4). Night looks here too (88076c9c) */
#define ORDERLY    W(0xa20511c0u)      /* 880771c4 leaves a1b2c3fe here before its reset; the reset at the end of an assertion or exception (880bd538) comes without it. Night clears it late in its start (880b5e18) */
#define SECOND     W(UNCACHED(TRIED_AT))      /* so an exception before that would find it once more, and the same start again and again: our own mark tells that this is the second time */
#define TICKS      W(0xa1a02014u)      /* 16384 Hz */
#define KNOB_ON    (W(0xa1a05008u)>>31)   /* the switch in the knob, works without any set-up; Night asks the same bit (880befcc) */
#define KEY_CTRL   W(0xa1a0500cu)      /* 1f3c4021 is Night's own setting (880bf2b8): five columns, four rows, 14 ms */
#define KEY_MENU   (W(0xa1a05000u)>>28&1)   /* code 28: column 3, row 4 */
#define DOG_TIME   W(0xa1a0200cu)
#define DOG        W(0xa1a02008u)
void bridge(u32);
static void flush(void){ __asm__ volatile(".word 0xbc000000; nop; nop; nop"); }      /* the whole instruction cache, as 88075570 */
static void __attribute__((noinline)) wait(void){ u32 t0=TICKS; for(u32 n=0;n<100000 && TICKS-t0<164;n++); }      /* 10 ms */
/* The first instructions, 49 words that have to be right; everything after them is guarded by the sum over the sector.
   No interrupts. 150 ms that only read a clock: the cable tool takes the radio over 30..40 ms after a reset, so no fault further down can shut it out.
   The sum, which begins with 1, because an empty sector full of zeros must not pass; if it is wrong, Night starts at once. Then a stack of our own, because the ROM promises none. The way to Night alone goes back to the ROM's stack and status */
__asm__(".section .start,\"ax\"\n.globl start\n.set push\n.set noreorder\n.set noat\n"
 "start: move $9,$29\nmfc0 $8,$12\nli $10,-2\nand $10,$8,$10\nmtc0 $10,$12\nnop\nnop\nnop\n"
 "lui $2,0xa1a0\nlw $3,0x2014($2)\nlui $4,0x20\n1: lw $5,0x2014($2)\naddiu $4,$4,-1\nsubu $5,$5,$3\nbeq $4,$0,2f\nsltiu $5,$5,2458\nbne $5,$0,1b\nnop\n"
 "2: lui $2,0xa803\nori $2,$2,0xf000\nori $3,$2,0xff4\nli $4,1\n3: lw $5,0($2)\naddiu $2,$2,4\nsll $6,$4,1\nsrl $4,$4,31\nor $4,$4,$6\nbne $2,$3,3b\naddu $4,$4,$5\nlw $5,0($2)\nnop\nbeq $4,$5,4f\nlui $2,0xa1a4\n"
 "lui $3,0x5d00\nori $3,$3,0x106\nsw $3,-0xff8($2)\nmove $4,$0\nlui $2,0x8804\nori $2,$2,0x10\nmtc0 $8,$12\nnop\nnop\njr $2\nnop\n"
 "4: lui $29,0xa1c0\nori $29,$29,0x77c0\nsw $9,16($29)\nsw $31,20($29)\nsw $8,24($29)\njal resident\nnop\n"
 "lw $9,16($29)\nlw $31,20($29)\nlw $8,24($29)\nnop\nmtc0 $8,$12\nnop\nnop\nnop\nbne $3,$0,1f\nmove $4,$0\nmove $29,$9\n1: jr $2\nnop\n.set pop\n.previous");
static const u32 place[2]={SLOT_A,SLOT_B};
static u32 seq(u32 slot){                                              /* 0: nothing usable */
    const volatile Head *h=(const volatile Head*)UNCACHED(slot);
    return h->magic==SLOT_MAGIC && h->good==SLOT_GOOD && h->seq==~h->seq_inv && h->size>=20 && h->size<=SLOT_SIZE-SLOT_IMAGE && h->load>=LOAD_LOW && h->load<=LOAD_END-h->size && !((h->size|h->load|h->from|h->end)&3)?h->seq:0;
}
static int menu(void){                                                 /* held while the radio is switched on */
    u32 old=KEY_CTRL,k=0; KEY_CTRL=0x1f3c4021u;
    for(u32 i=0;i<9;i++){ wait(); if(i>3)k+=KEY_MENU; }
    KEY_CTRL=old; return k>=4;
}
/* Night's restart for a computer on the cable (880be040, 88079752 and our command b, all by 880bb5f4) leaves this record. Night's first stage then calls the monitor of the ROM, which needs
   the ROM's own stack, because the tools load over ours, and no watchdog, because nobody feeds it there */
static int cable(void){ u32 p=W(0x81c00278u); return (W(0x81c000ccu)&0x40) && !(p&3) && (p>>16|0x2000)==0xa1c0 && W(p)==0x4e6a821cu; }
unsigned long long __attribute__((used)) resident(void){               /* low word: where to go on; high word: our stack stays */
    u32 why=0;
    if(cable())why=W_LINE;
    else if(ROM_CAUSE&1)why=W_CRASH;                                        /* the watchdog: something hung */
    else if(menu())why=W_KEY;
    else if(!(seq(SLOT_A)|seq(SLOT_B)))why=W_NOTHING;
    else if(!known() || relocate(S1,S1E,STAGE1_AT,S2,(u32)bridge)!=1)why=W_OTHER;      /* another firmware was put into the chip: it starts by itself */
    event(EV_START|why);                                               /* 0: goes on */
    if(why)return S1;
    DOG_TIME=0x30000; DOG=1;                                           /* 6 s, then the chip restarts and Night starts alone; Night's own start sets it again */
    flush(); return (unsigned long long)1<<32|STAGE1_AT;
}
static u32 __attribute__((noinline)) crc(u32 c,const volatile u32 *p,u32 n){      /* start with 0 or go on with the last result */
    u32 tab[16]; c=~c; for(u32 i=0;i<16;i++){ u32 k=i; for(u32 b=0;b<4;b++)k=(k>>1)^(0xedb88320u&-(k&1)); tab[i]=k; }
    for(;n;n--){ c^=*p++; for(u32 i=0;i<8;i++)c=(c>>4)^tab[c&15]; }
    return ~c;
}
/* one word of every 256 bytes: tells any other build apart in some milliseconds */
static u32 sample(u32 a,u32 end){ u32 c=0; if(a>>22!=0x88000000u>>22 || end>>22!=0x88000000u>>22)return 0; for(;a<end;a+=256)c=(c<<1|c>>31)+W(UNCACHED(a)+(a>>6&252)); return c; }
/* called by the first stage in place of the second one: chip and memory are at full speed, nothing of Night's application has run */
void bridge(u32 arg){
    u32 first=seq(SLOT_B)>seq(SLOT_A),soft=ROM_CAUSE&0x10,why=soft && (ORDERLY!=0xa1b2c3feu || SECOND==TRIED)?W_CRASH:KNOB_ON?0:W_OFF;      /* the word lies in the PSRAM, which answers only from here on. Knob off: Night is just switching the radio off, or it only charges */
    SECOND=soft && !why?TRIED:0; if(!soft)ORDERLY=0;                   /* left from an earlier start, it would make the next crash look like an orderly restart: Night clears it only after a restart */
    for(u32 t=0;t<2 && !why;t++){
        u32 slot=place[t^first],n,i; const volatile Head *h=(const volatile Head*)UNCACHED(slot); const volatile u32 *s=(const volatile u32*)UNCACHED(slot+SLOT_IMAGE); u32 at=h->load; volatile u32 *d=(volatile u32*)UNCACHED(at);      /* everything past the data cache: nothing old may be left in it when the other place has to be taken, or for the cleared part */
        if(!seq(slot) || sample(h->from,h->end)!=h->night)continue;
        n=h->size/4; for(i=0;i<n;i++)d[i]=s[i];
        if(crc(crc(0,&h->magic,9),d,n)!=h->crc || d[0]!=MODULE_MAGIC || d[2]!=n*4 || d[3]<at+n*4 || d[3]>LOAD_END)continue;
        for(;i<(d[3]-at)/4;i++)d[i]=0;
        if(relocate(S2,S2E,STAGE2_AT,SYSINIT,d[1])!=2)continue;
        flush(); if(((u32(*)(void))d[4])()){ why=W_REFUSED; break; }    /* the module's early entry: settings, lock, flash shadow. It looks before it changes anything. After it has run the caches know the module, so no second one is loaded over it */
        event(EV_START|(W_SLOT_A+(t^first))); flush(); ((void(*)(u32))STAGE2_AT)(arg);
    }
    DOG=0x10; DOG_TIME=0;                                              /* off again, as 880777b8 */
    event(EV_START|(why?why:W_NOTHING)); flush(); ((void(*)(u32))S2)(arg);      /* Night's own second stage */
    for(;;);                                                           /* never reached: the second stage does not return */
}
