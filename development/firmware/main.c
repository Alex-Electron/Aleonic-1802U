/* Aleonic's own start, step 2c: 0.2 (screen, keys, knob, fast clock, big memory) the receiver of radio.c and the second processor of core.c, and the loudspeaker of sound.c, switched on by commands over the cable, one part at a time.
   No Night anywhere. Not touched: flash chip and its controller (the program of the second processor is only read there), charger and fuses of the power chip, cable switch (GPIO27), the transmit chain.
   Commands: 01 tables of the radio, 02 receiver on, 03 receiver and second processor off, 04 second processor, 05 listen with it, 06 stop listening, 07 speaker with a quiet test tone, 08 speaker with the receiver, 09 speaker off, 0a beep of the keys on or off, 2x clock of the processor (x: 0 2 5 9 b c d), 10 hang on purpose (does the watchdog lead back into the monitor?), fe leave.
   Loaded by the monitor of the chip's ROM and called once; it does not return. Leaving: hold EXIT for two seconds, turn the knob off, command fe, or the watchdog after ten seconds: all lead into the monitor. */
#include "own.h"
#include "start.h"
#include "app/mod/app.h"
#include "app/mod/satstage.h"
#include "app/mod/radio.h"
#include "app/mod/keep.h"
#include "app/ui/pages.h"
#include "rec.h"
#define DOG_TIME W(0xa1a0200cu)        /* 32768 Hz */
#define DOG      W(0xa1a02008u)
#define EVENT    W(0xa1a3f008u)        /* to the computer; reads 1 in bit 0 when free */
#define COMMAND  W(0xa1a3f010u)        /* from the computer */
#define GPIO_OUT W(0xa1a03004u)
#define GPIO_SET W(0xa1a03010u)
#define LCD      0xa1a11000u           /* bus of the screen */
#define KEYS     0xa1a05000u
#define SHOWS_DATA 0x04000000u         /* GPIO26: 1 data, 0 command */
#define LCD_RESET  0x80000000u
enum { E_START=0xa1e00001u,E_PINS,E_POWER,E_LCD,E_PICTURE,E_KEYS,E_CLOCK,E_MEMORY,E_TESTED,E_TABLES,E_RX,E_CORE,E_LISTEN,E_FAST,E_SOUND,E_PIECE=0xa1e10000u,E_FAULT=0xa1ef0000u,E_BYE=0xa1e0ffffu };
volatile u32 live[L_N] __attribute__((section(".live")));    /* for the computer */
static void event(u32 v){ for(u32 n=0;n<20000 && !(EVENT&1);n++); EVENT=v; }
void feed(void){ if(DOG&8)DOG=0x10000; }
void fault(u32 v){ if(!live[L_FAULT]){ live[L_FAULT]=v; event(E_FAULT|(v&0xffff)); } }
void ms(u32 n){ u32 t=TICKS; n=(n*SECOND_+999)/1000+1; while(TICKS-t<n)feed(); }
/* What Night leaves before a restart for the computer (880bb5dc, 8804094c): the ROM turns bit 22 into bit 6 of 81c000cc, the start in the flash chip finds the word and calls the monitor.
   The two words of the memory's timing are left out: then the start does not set it before the monitor. */
static void request(void){
    volatile u32 *p=(volatile u32*)0xa1c00220u; for(u32 i=1;i<6;i++)p[i]=0;
    p[0]=0x4e6a821cu; W(0xa1c00278u)=0x81c00220u; W(0xa1a000a0u)=W(0xa1a000a0u)|0x400000u;
}
/* sound_close calls FAR code even when audio is idle. Only run has a
   complete big image and initialized bigbss. Keep early reset independent. */
static volatile u32 run_ready;
static void __attribute__((noinline)) close_loaded(void){
    sound_close(); core_stop(); if(rf_state)rf_off();
}
static void __attribute__((noreturn)) leave(void){
    if(run_ready)close_loaded();
    request(); event(E_BYE); ms(20);
    for(;;){ W(0xa1a00000u)=0xa50001u; W(0xa1a00004u)=0x80000000u; }      /* reset of the chip; the watchdog stands behind it */
}
/* true switching off, as Night does it (8807ae00, 880771c4; its register 15 belongs to the charger and is left out): the power chip is told, then the chip lets go of its own supply. NOT TRIED ON THE RADIO: afterwards the
   cable cannot wake it, so only an empty battery comes here, or the knob after command 1a. Should the supply stay, the watchdog starts the flash chip after ten seconds */
int off_for_good;
void __attribute__((noreturn)) power_down(void){
    sound_close(); core_stop(); if(rf_state)rf_off(); event(E_BYE); GPIO_CLR=TX_PINS; ms(20);
    static const u32 w[]={0x3e8000,0x460000,0x020200,0x3b0000,0x110003,0x010350}; for(u32 i=0;i<sizeof w/sizeof*w;i++)power_chip(w[i]);
    u32 t=TICKS; while(W(0xa1a0a004u)&0x20 && TICKS-t<1640);
    W(0xa1a00000u)=0xa50001u; W(0xa1a000a4u)=0; for(;;);
}
/* waits until (status & mask)==want, at most 20 ms: a bus that does not answer must not stop the program */
int until(u32 status,u32 mask,u32 want){
    u32 t=TICKS; while((W(status)&mask)!=want)if(TICKS-t>328){ if(!live[5]){ live[5]=status; event(E_FAULT|(status&0xffff)); } return 0; }
    return 1;
}
/* The channel knob: GPIO4 and GPIO6 are equal at rest and both change at every click, to the right GPIO4 first, to the left GPIO6 first; 10 ms lie between the two when it is turned quickly.
   Knob and keys are looked at by an interrupt every 2 ms, so nothing the program does can miss them */
static u8 rest,first_moved; static signed char last_way; static volatile int clicks; static volatile u8 keys_on;
static void turned(void){
    u32 g=GPIO_IN; u8 a=g>>4&1,b=g>>6&1;
    if(a!=b){ if(!first_moved)first_moved=a!=rest?1:2; return; }
    if(a==rest){ first_moved=0; return; }               /* went back without a click */
    rest=a; if(first_moved)last_way=first_moved==1?1:-1; else live[L_LOST]++;      /* the middle was missed: most probably the same way as before */
    first_moved=0; live[L_KNOB]+=(u32)(int)last_way; clicks+=last_way;
}
static volatile u8 queue[64]; static volatile u8 q_in,q_lost; static u8 q_out;      /* places of the matrix, bit 7: released */
static void enqueue(u32 v){ u8 n=(u8)((q_in+1)&63); if(n!=q_out){ queue[q_in]=(u8)v; q_in=n; } else q_lost=1; }
static void look(void){                                /* a key counts after 24 ms without any change */
    static u32 raw[2],held[2],since; u32 k[2]={W(KEYS),W(KEYS+4)},now=TICKS;
    if(k[0]!=raw[0] || k[1]!=raw[1]){ raw[0]=k[0]; raw[1]=k[1]; since=now; return; }
    if(now-since<=400 || (k[0]==held[0] && k[1]==held[1]))return;
    for(u32 i=0;i<64;i++){ u32 b=1u<<(i&31),h=held[i>>5]&b,n=k[i>>5]&b; if(h!=n){ enqueue(n?i:i|0x80); if(n){ live[L_KEY]=i; live[L_PRESSED]++; sound_beep(); } } }
    held[0]=k[0]; held[1]=k[1];
}
#define TIMER(o) W(0xa1a02000u+(o))
#define IRQ_TICK (1u<<10)
static void tick_on(void){ TIMER(0)=0; TIMER(0x20)=1; TIMER(0)=0x50000000u|1u<<24|33; TIMER(0x18)=1; W(0xa1a01008u)=IRQ_TICK; }      /* start again by itself, 33/16384 s */
int power_chip(u32 word){       /* register<<16 | value, as the ROM does it (81e0134c, 81e01460) */
    switch(word>>16){                  /* charger, fuses, reset: never, whatever a table says */
    case 0x0f: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x21: case 0x22: case 0x23: case 0x30: live[5]=word; event(E_FAULT|word>>16); return 0; }
    if(!until(PWR+4,EMPTY,0x100000))return 0;
    W(PWR+8)=word&0x3ffffff;
    return until(PWR+4,EMPTY,0x100000);
}
static void send(int data,const u8 *p,u32 n){
    if(!until(LCD+4,EMPTY,0x100000))return;            /* the line between command and data may only move when the bus is quiet */
    if(data)GPIO_SET=SHOWS_DATA; else GPIO_CLR=SHOWS_DATA;
    while(n){ u32 room=W(LCD+4)>>16&31; if(!room && !until(LCD+4,0x1f0001,0x100000))return; for(;room && n;room--,n--)W(LCD+8)=*p++; }
    until(LCD+4,EMPTY,0x100000);
}
static void steps(const u32 *p,u32 n){
    for(;n--;p++){
        u32 v=*p&0xfffffff; u8 b=(u8)v;
        switch(*p>>28){
        case 1: ms(v); break;
        case 2: send(0,&b,1); break;
        case 3: send(1,&b,1); break;
        case 4: if(v)GPIO_SET=LCD_RESET; else GPIO_CLR=LCD_RESET; break;
        case 5: power_chip(v); break;
        case 6: W(LCD+0x18)=v; break;
        }
    }
}
#define DO(t) steps(t,sizeof t/sizeof*t)
static void show_on(void){ DO(lcd_show); }
#define LOADED 10240u                                   /* bytes: the pieces of the program come in here, later a red screen */
BootAudio loaded;
_Static_assert(sizeof loaded==LOADED && _Alignof(BootAudio)==_Alignof(u32),"loader ABI");
static void window(u32 y,u32 h){ u8 x[4]={0,0,0,W_-1},r[4]={0,(u8)y,0,(u8)(y+h-1)},c; c=0x2a; send(0,&c,1); send(1,x,4); c=0x2b; send(0,&c,1); send(1,r,4); c=0x2c; send(0,&c,1); }
static void red(void){ for(u32 i=0;i<LOADED/4;i++)loaded.words[i]=0xe35fe35fu; for(u32 y=0;y<H_;y+=32){ window(y,32); send(1,(u8*)loaded.words,LOADED); feed(); } }      /* no program for the screen: the inverse of A02018 */
/* --- fast clock and big memory, in the order of Night's first stage (8804087c, 88040558, 81c00660, 81c00680, 8804073c, 88040530, 88040384) --- */
#define UNLOCK W(0xa1a00000u)=0xa50001u
#define LOCK   W(0xa1a00000u)=0xa50000u
#define RAM    0xa2000000u
#define RAM_IDENT W(0xa18c0004u)       /* 1: the memory shows its registers instead of its contents */
static int clock_on(void){
    u32 t=TICKS,v=0;
    UNLOCK; W(0xa1a00044u)=0; W(0xa1a00044u)=0x110011u;
    while(!((v=W(0xa1a00048u))&0x1000000u))if(TICKS-t>1640){ W(0xa1a00044u)=0; LOCK; live[L_CLOCK]=v; live[L_FAULT]=0xa1a00048u; event(E_FAULT|0x48); return 0; }      /* Night waits here for ever */
    live[L_LOCK]=TICKS-t; if(!live[L_LOCK])live[L_LOCK]=1; /* zero is reserved for Flash, PLL can lock within one tick */ live[L_CLOCK]=v;
    W(0xa1a00044u)=W(0xa1a00044u)|0x10001000u; W(0xa1a00048u)=0x40000020u; LOCK; W(0xa1a000d4u)=3;
    for(u32 i=0;i<2;i++){ UNLOCK; W(0xa1a00050u)=0x43; LOCK; }          /* memory bus 78 MHz */
    return 1;
}
static u32 memory_on(void){            /* the size in bytes, 0: no answer that makes sense */
    volatile uint16_t *p=(volatile uint16_t*)(RAM+0x10e21eu); u32 keep=W(0xa1a0c000u),x; uint16_t h;
    W(0xa1a0c008u)=keep; W(0xa1a04000u)=1;
    h=*p; RAM_IDENT=1; *p=h; (void)RAM_IDENT; RAM_IDENT=0;              /* writes its set-up register: address lines carry the value */
    W(0xa1a0440cu)=0x100f040du; W(0xa1a04418u)=0x302015u; W(0xa1a04000u)=0;
    h=*(volatile uint16_t*)RAM; h=*(volatile uint16_t*)RAM; W(0xa1a0c000u)=keep; (void)W(0xa1a0c000u);
    x=W(0xa1a01014u); W(0xa1a01014u)=x; W(0xa1a04410u)=0x4000;
    RAM_IDENT=1; h=*(volatile uint16_t*)(RAM+0x80000u); (void)RAM_IDENT; RAM_IDENT=0; live[L_ID]=h;
    return (h&31)==13 && (h>>8&7)<6?0x200000u<<(h>>8&7):0;
}
#define FROM_FLASH 0x48534c46u            /* the start out of the flash chip (flash/loader.c) leaves this in the place of the first piece, then address, words, sum of the big part. Night's first stage has run then: clock and big memory are on */
enum { T_NONE,T_GOOD=7,T_BAD };       /* the whole memory was tested with 0.2; here only: is the upper half really there, do single bytes and halves arrive */
static void bad(u32 a,u32 got){ if(!live[L_ERRORS]++){ live[L_BAD]=a; live[L_GOT]=got; } }
static void small(void){
    u32 size=live[L_SIZE]; volatile u8 *b=(volatile u8*)RAM; volatile uint16_t *h=(volatile uint16_t*)RAM;
    for(u32 s=size/2;s>=0x10000;s/=2)W(RAM+s)=s; W(RAM)=0x12345678u; for(u32 s=size/2;s>=0x10000;s/=2)if(W(RAM+s)!=s)bad(RAM+s,W(RAM+s)); if(W(RAM)!=0x12345678u)bad(RAM,W(RAM));
    for(u32 i=0;i<4;i++){ W(RAM+64)=0x11223344u; b[64+i]=0xa5; u32 w=(0x11223344u&~(255u<<8*i))|0xa5u<<8*i; if(W(RAM+64)!=w)bad(RAM+64,W(RAM+64)); if(b[64+i]!=0xa5)bad(RAM+64+i,b[64+i]); }
    for(u32 i=0;i<2;i++){ W(RAM+64)=0x11223344u; h[32+i]=0xbeef; u32 w=(0x11223344u&~(65535u<<16*i))|0xbeefu<<16*i; if(W(RAM+64)!=w)bad(RAM+64,W(RAM+64)); if(h[32+i]!=0xbeef)bad(RAM+64+2*i,h[32+i]); }
}
/* What lies in the big memory: letters, tables, code. The computer puts it piece by piece into the place of the picture: mark, offset, number of words (bit 31: the last one), sum, the words; the mark comes last.
   The first piece is there before the start. Nothing is drawn before */
static int pieces_in(void){
    extern u32 big_begin[]; volatile u32 *s=(volatile u32*)loaded.words,*d=(volatile u32*)((u32)big_begin|0x20000000u);
    if(s[0]==FROM_FLASH){
        const volatile u32 *f1=(const volatile u32*)s[1]; u32 n1=s[2],want_sum=s[3];
        const volatile u32 *f2=(const volatile u32*)s[4]; u32 n2=s[5],sum=0;
        for(u32 i=0;i<n1;i++){ d[i]=f1[i]; if(!(i&4095))feed(); }
        for(u32 i=0;i<n2;i++){ d[n1+i]=f2[i]; if(!(i&4095))feed(); }
        for(u32 i=0;i<n1+n2;i++)sum=(sum<<1|sum>>31)+d[i];
        if(sum!=want_sum)return 0;
        goto in;
    }
    for(u32 k=0;;k++){
        u32 t=TICKS; while(s[0]!=0x4c455454u){ feed(); if(!k || TICKS-t>3*SECOND_)return 0; }
        u32 at=s[1],n=s[2]&0xffff,last=s[2]>>31,sum=0; live[L_LEVELS]=0x20+k;
        if(at>0x28000 || n>LOADED/4-4)return 0;
        for(u32 i=0;i<n;i++)d[at+i]=s[4+i];
        for(u32 i=0;i<n;i++)sum=(sum<<1|sum>>31)+d[at+i];
        if(sum!=s[3]){ bad((u32)(d+at),sum); return 0; }
        s[0]=0; event(E_PIECE|k); if(last)break;
    }
in: __asm__ volatile(".word 0xbc000000\n\tnop\n\tnop"); return 1;
}
/* everything that interrupts the program (entry.S, 81c00280). Only the sound may; anything else is written down and shut off. A mistake of the program itself is reported, then back into the monitor */
void irq(u32 cause,u32 at);
void irq(u32 cause,u32 at){
    if(cause&0x3c){ GPIO_CLR=TX_PINS; W(0xa1a0100cu)=~0u; live[L_CAUSE]=cause; live[L_EPC]=at; fault(0xe0000000u|(cause&0xff)); event(at); leave(); }
    u32 s=W(0xa1a01000u); live[L_IRQS]++;
    if(s&~(IRQ_SOUND|IRQ_TICK)){ W(0xa1a0100cu)=s&~(IRQ_SOUND|IRQ_TICK); live[L_CAUSE]=s; }
    if(s&IRQ_SOUND){ core_take(); sound_turn(); }
    if(s&IRQ_TICK){ TIMER(0x20)=1;
#ifdef OWN_TX
        tx_guard();
#endif
        if(keys_on){ turned(); look(); } }
}
static void __attribute__((noreturn)) run(void);
void __attribute__((noreturn)) start(u32 status){
    extern u32 bss_begin[],bss_end[];           /* the loader has put the letters into the place for the picture */
    for(u32 *p=bss_begin;p<bss_end;p++)if(p<loaded.words || p>=loaded.words+LOADED/4)*(volatile u32*)p=0;
    for(u32 i=0;i<L_N;i++)live[i]=0;
    GPIO_CLR=TX_PINS; GPIO_OUT=TX_PINS;                /* first of all: the transmitter stays off */
    COMMAND=1u<<16; DOG_TIME=10*32768; DOG=1; request();
    live[L_STATUS]=status; W(0xa1a0100cu)=~0u; irq_back(0x401); /* line 0: the interrupts of the chip, all masked */ live[0]=0x414c4f35; live[L_RESET]=W(0xa1a0000cu); core_hold(); W(0xa1b00000u)=0; event(E_START);     /* after a warm restart the second processor may still have orders */
    for(u32 i=0;i<sizeof pins/sizeof*pins;i++)W(pins[i][0])=pins[i][1];
    W(0xa1a24008u)=W(0xa1a24008u)|0x10;                /* as 8808ced0 */
    GPIO_CLR=TX_PINS; event(E_PINS);
    W(PWR)=0; W(PWR+0x0c)=0x100b0007; W(PWR)=0x2019d821; W(PWR+0x1c)=0;       /* as the ROM opens it; the slow divider holds for every clock of the chip */
    for(u32 i=0;i<sizeof power/sizeof*power;i++)power_chip(power[i]);
    event(E_POWER);
    GPIO_CLR=SHOWS_DATA|0x200; GPIO_SET=LCD_RESET; GPIO_OUT=SHOWS_DATA|LCD_RESET|0x200; W(0xa1a03008u)=0x40000; GPO_SET=0x100;      /* read on the radio while Night was sending (25.12.2026): GPIO9 driven LOW and GPO8 high, always; GPIO18, the plug, is an input */
    W(LCD+0x0c)=0x00010002;     /* 6.5 MHz at 26 MHz; Night wants 10 and gets the same divider (880c0354) */
    W(LCD)=0x08071433; W(LCD+0x1c)=0x80;
    DO(lcd_on); event(E_LCD);
    /* the letters lie in the big memory, so it comes before the first picture. */
    if(loaded.words[0]==FROM_FLASH || clock_on()){ event(E_CLOCK); live[L_SIZE]=loaded.words[0]==FROM_FLASH?0x400000:memory_on(); event(E_MEMORY); if(live[L_SIZE]){ live[L_LEVELS]=1; small(); live[L_LEVELS]=2; live[L_STAGE]=live[L_ERRORS]?T_BAD:pieces_in()?T_GOOD:T_NONE; live[L_LEVELS]=3; } else { live[L_FAULT]=0xa2080000u; event(E_FAULT|0x80); } }
    W(KEYS+0x0c)=0; ms(1); W(KEYS+0x0c)=0x1f3c4021; W(KEYS+0x18)=1; ms(50); rest=GPIO_IN>>4&1;
    if(live[L_STAGE]!=T_GOOD){ red(); DO(lcd_show); power_chip(0x3e9207); event(E_PICTURE); for(;;){ feed(); if((COMMAND&255)==0xfe || !(W(KEYS+8)>>31))leave(); } }
    extern u32 bigbss_begin[],bigbss_end[],stack_top[];      /* variables and stack of the screens: big memory, through the cache */
    for(u32 *p=bigbss_begin;p<bigbss_end;p++)*(volatile u32*)((u32)p|0x20000000u)=0;
    for(u32 a=(u32)stack_top-0x8000;a<(u32)stack_top;a+=4)W(a|0x20000000u)=0xa5a5a5a5u;
    __asm__ volatile(".set push\n.set noreorder\nmtc0 $0,$12\nnop\nnop\nnop\n.word 0xbc000000\nnop\nnop\nmove $sp,%0\nli $t0,0x401\nmtc0 $t0,$12\njr %1\nnop\n.set pop"::"r"((u32)stack_top-32),"r"(run):"t0"); __builtin_unreachable();
}
/* ---- from here on in the big memory: the screens of Aleonic. The loop is the one of 0.36A without the old firmware ---- */
volatile u32 second=SECOND_;
/* register 3E: light of the screen, and the lamp (8807a54c, outputs 4 red and 5 green, seen on the radio 24.12.2026). Brightness of the lamp as Night has it */
static u32 light_now,lamp_now; volatile u32 lamp_read;
static void lights(void){ power_chip(0x3e8000u|light_now|(lamp_now&1?0x4840u:0)|(lamp_now&2?0x2408u:0)); }
void light_level(u32 l){ static const u8 v[8]={0,1,1,2,3,5,6,7}; if(l>7)l=7; light_now=l?0x1200u|v[l]:0; lights(); }
void lamp(u32 which){ if(which!=lamp_now){ lamp_now=which; lights(); lamp_read=bus_read(0,0x3e); } }      /* 0 dark, 1 red, 2 green */
void light_off(void){ light_level(0); }
u32 millis(void){ static u32 last,part,m; u32 t=TICKS; part+=(t-last)*1000u; last=t; if(part>=second){ m+=part/second; part%=second; } return m; }
static void clock_check(void){                         /* 512 pieces of sound are 7.68 s by the crystal */
    static u32 t,n; u32 p=live[L_PLAYED],now=TICKS; if(!sound_state || !by_irq){ n=0; return; }
    if(!n || p<n){ static u32 seen; if(p!=seen){ if(seen){ n=p; t=now; } seen=p; } return; }
    if(p-n>=512){ u32 s=(now-t)/(p-n)*200/3+((now-t)%(p-n))*200/3/(p-n); if(s>15000 && s<22000)second=s; live[L_B6]=s; n=p; t=now; }
}
/* battery and volume knob: converter of the power chip, channel 0 and 1 by turns (88079fc8, 880bb4ce). The words are where the screens look for them (app.c, battery.h) */
volatile u32 battery_tick,adc_sar;
/* Night 0x82022be0 starts at 0x8400. 0x880bb50c selects period 0
   and 0x88079fc8 preserves VREF[10:9] = 2 for both ADC inputs. */
#define ADC_REF (2u<<9)
static void measure(u32 now){
    static u32 at,ring[8],sum; static u8 ch,asked,k,have;
    if(now-at<(asked?2u:60u))return;
    if(!asked){ power_chip(0x3b0000u|ADC_REF|1|(1u<<ch)<<1); at=now; asked=1; return; }
    u32 v=bus_read(0,0x20); at=now; asked=0; if(v==~0u || !(v&1024))return;
    v&=1023; if(!ch){ if(!have)for(u32 i=0;i<8;i++){ ring[i]=v; have=1; sum=8*v; } sum+=v-ring[k]; ring[k]=v; k=(k+1)&7; MEM32(0x82062644u)=sum; battery_tick=TICKS; live[L_BUS]=v; }
    else{ MEM16(0x82062604u)=(u16)v; live[L_BUS2]=v; }
    ch^=1;
}
static u32 down,since,repeated;
static __attribute__((noinline)) void keys(u32 now){
    if(q_lost){ q_lost=0; down=0; key_shift=0; q_out=q_in; }
    if(down && !repeated && now-since>=100u*long_press){ repeated=1; since=now; app_key(down,KEY_HELD); }
    while(q_out!=q_in){
        u32 v=queue[q_out]; q_out=(u8)((q_out+1)&63);
        u8 bit=(v&0x7f)==K_TOP?1:(v&0x7f)==K_P2?2:0; key_shift=(u8)(v&0x80?key_shift&~bit:key_shift|bit);
        if(v&0x80){ if(down==(v&0x7f)){ app_key(down,repeated?KEY_LONG:KEY_SHORT); down=0; } continue; }
        if(key_shift&~bit){ down=0; app_key(v,KEY_SHIFTED); continue; }
        down=v; since=now; repeated=0; app_key(v,KEY_DOWN);
    }
    if(down && repeated && now-since>=120){ since=now; app_key(down,KEY_REPEAT); }
}
static u8 strip=4,part;
extern volatile u8 meter_pick;
static void to_panel(void){ u32 *p=(u32*)fb; for(u32 i=0;i<W_*H_/2;i++){ u32 v=~p[i]; p[i]=(v&0x00ff00ff)<<8|(v>>8&0x00ff00ff); } }      /* this panel shows the inverse; high byte first */
static void push(void){ u32 y=part?BARS_Y:strip*32u,h=part?BARS_H:32; window(y,h); send(1,(u8*)(fb+y*W_),h*W_*2); if(++strip==4){ part=0; live[L_PICTURES]++; } }
static void whole(void){ to_panel(); for(strip=0,part=0;strip<4;)push(); }
u8 uart_cps;
void uart_set(int cps){
    uart_cps=(u8)(cps!=0);
    W(0xa1a03004u)=1u<<27;
    if(uart_cps)W(0xa1a03014u)=1u<<27; else W(0xa1a03010u)=1u<<27;
}
static void __attribute__((noreturn)) run(void){
    run_ready=1;
    for(u32 a=0x82020000u;a<0x820c0000u;a+=4)W(a|0x20000000u)=0;      /* the old firmware's variables: the screens still look at some of them, and after switching on there is anything in the memory */
    /* page_boot already uses the packed strings from pages.o. */
    unpack_labels();
    page_boot(VERSION); whole(); show_on(); light_level(6); event(E_PICTURE); keys_on=1; tick_on(); event(E_KEYS);
    if(processor_clock(13))event(E_FAST);
    MEM32(0x820233c4u)=0; MEM32(0x820233c8u)=1; MEM16(0x82062606u)=690; MEM16(0x82062608u)=47; MEM32(0x82062644u)=0; MEM32(0x820b84b4u)=0; MEM16(0x820b84b8u)=0; MEM32(0x820274c0u)=0;
    /* Night 8807af9c. Select SAR reference 1 without disturbing
       clock, polarity or the other bits of the live PMU register. */
    u32 sar=bus_read(0,0x1d);
    if(sar<0xffffu){
        u32 ref=(sar&~0x300u)|0x100u;
        if(sar!=ref)power_chip(0x1d0000u|ref);
        adc_sar=sar<<16|bus_read(0,0x1d);
    }
    live[L_B4]=(u32)nv_load(); rf_hz=433200000u;
    if(!live[L_FAULT] && rf_tables())event(E_TABLES);
    if(rf_state==RF_TABLES && core_start())event(E_CORE);
    if(core_state==CORE_READY && sound_open()){ sound_mode=0; event(E_SOUND); }
    MEM8((u32)app_ctx+0x8a)=6; keep_start(); chip_lock();
#ifdef OWN_TX
    { extern u8 tx_pin,tx_strong,tx_home; if(!live[L_LOCK])tx_home=tx_pin=tx_strong=1; }
#endif
    radio_init(); app_init(); MEM16((u32)app_ctx+0x70)=SPARE; app_enter(); event(E_LISTEN);
    u32 drawn=millis()-1000,off=0,frozen=0;
    static u32 named;
    for(;;){ if(live[L_FAULT]!=named){ named=live[L_FAULT]; if(named)app_fault(named); }
        u32 now=millis(),c=COMMAND&255; feed(); live[L_TURNS]++; live[L_RF]=rf_state; live[L_HZ]=rf_hz; live[L_CORE]=core_state; live[L_PINS]=GPIO_IN; live[L_SWITCH]=W(KEYS+8); live[L_OPEN]=W(0xa1b0001cu); live[L_LEVEL]=(u32)(-10*(int)(W(0xa1b00074u)&255));
        core_sound(); clock_check(); measure(now); state_poll(now); radio_watch(); rec_poll(now); mic_measured(); mic_follow(); lna_follow();
#ifdef OWN_TX
        if(!tx_on)
#endif
        if(GPIO_IN&TX_PINS)GPIO_CLR=TX_PINS;
        if(c==0xb || c==0xc){
            static u32 at,v; if(c==0xb)at=0; if(!(at&3))v=at<4*L_N?live[at>>2]:at<4*L_N+4?EVENT:W(0xa1a3f00cu); W(0xa1a3f014u)=v>>(at++&3)*8&255; COMMAND=1u<<16; W(0xa1a3f018u)=1; c=0; }
        if(c){ COMMAND=1u<<16; W(0xa1a3f018u)=1; if(c==0xfe)leave(); event(0xff000001u);
            if(c==7)sound_mode=1; if(c==8)sound_mode=0; if(c==0xa)beeps^=1; if(c==0x10)for(;;);
            if(c>=0x80 && c<0xc0)enqueue(c&63); if(c>=0xc0 && c<0xfe)enqueue((c&63)|0x80); if(c==0x14){ frozen=now?now:1; fb_pack(); } if(c==0x15)frozen=0;
            if(c==0xe || c==0xf)rf_shift(rf_shifted+(c==0xe?100:-100)); if(c==0x11)afc_on^=1; if(c==0x1f){
#ifdef OWN_TX
                if(!tx_on && !relay)
#endif
                coder_bench();
            } if(c==0x21)mic_measure(-1,0); if(c==0x22)mic_try^=1; if(c==0x1b)side_free^=1; if(c==0x1c || c==0x1d)rf_far(rf_shifted+(c==0x1c?2500:-2500)); if(c==0x1e)rf_turn(!rf_side); if(c==0x17)knob_curve^=1; if(c==0x18)light_timer(); if(c==0x1a)off_for_good^=1;
            static u32 in_low,in_high; if(c>=0x40 && c<0x80){ in_high=in_high<<6|in_low>>26; in_low=in_low<<6|(c&63); } if(c==0x19)time_load(in_low,in_high);      /* the clock from the computer: 11 pieces of 6 bits */ if(c==0x16)radio_tune(rf_hz,!rf_wide,0);      /* measuring: moved receiver, following on or off, other width */
            if(c==0x27){ radio_tune(in_low,1,0); in_low=0; }
            if(c==0x28){ lna_mode=(u8)(in_low&3); lna_start(); in_low=0; }
            if(c==0x29){ radio_tune_am(in_low?in_low:rf_hz,0,1,0); in_low=0; }
            if(c==0x2a){ iq_start(in_low); in_low=0; }
            if(c==0x2b){ iq_stop(); }
            if(c==6)rec_end=live[L_PLAYED]; if(c==5)rec_end=0;      /* the picture for photo.py: out of the cache into the memory, and it stays for 50 s */
#ifdef OWN_TX

            if(c==0x2e){ extern void cable_dmr(u32); cable_dmr(in_low); in_low=0; }
            { extern void tx_self(u32); if(c==0x26){ tx_self(in_low); in_low=0; } }
#endif
            if(c==0x12)clicks++; if(c==0x13)clicks--; }      /* keys and knob from the computer: 80+place pressed, c0+place released, 12 right, 13 left */
        keys(now); if(clicks){ u32 s=irq_off(); int d=clicks; clicks=0; irq_back(s); if(key_shift){ down=0; app_twist(d); }else app_turn(d); }
        sat_poll();
        app_tick(now,1);
        if(frozen && now-frozen>50000)frozen=0;
        int refresh=frozen?0:app_urgent();
        if(refresh){
            app_draw();
            if(refresh==2 && strip==4){
                /* SPEC_FALL occupies y=51..114. Preserve the completed
                   heading and footer until the new sweep is available. */
                to_panel(); window(51,64); send(1,(u8*)(fb+51*W_),64*W_*2);
                live[L_PICTURES]++;
            }else whole();
            drawn=now;
        }
        else if(strip<4)push();
        else if(!frozen && app_dirty() && now-drawn>=(meter_pick?60u:app_busy()==2?700u:app_busy()==3?400u:app_busy()?200u:100u)){ part=app_dirty()==2; u32 t=TICKS; app_draw(); live[L_LEVELS]=TICKS-t; to_panel(); strip=part?3:0; drawn=now; }
        if(!(W(KEYS+8)>>31)){ if(!off)off=now?now:1; else if(now-off>100){ if(off_for_good)power_down(); leave(); } }else off=0;
    }
}
