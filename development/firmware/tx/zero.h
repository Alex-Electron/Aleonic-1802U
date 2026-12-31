/* The constant part of the two channels of the transmitter (8807ea40, 8807e8c8, 8807e820; surroundings 8807e204), once at the start, before the second processor runs. Part of radio.c, only with OWN_TX.
   The chain of the chip is on for a third of a second, the amplifier outside it stays shut (its pin is looked at, before and all along) and the power curve is nought.
   Four times seven halvings: both channels, each with the comparator the right way round and turned over; the mean takes the comparator's own error out.
   Not found, or not believable: tx_zero_ok stays 0 and the transmitter shut for good. No middle as a guess, as the receiver has it */
#define TXA(r) W(0xa1930000u+2*(r))
#define TXD(r) W(0xa1931000u+2*(r))
#define TX_PIN_UP (GPIO_IN&(1u<<19))
u8 tx_zero_ok; u32 tx_zero_seen[6];              /* the four results, 62 as written, TICKS it took */
static FAR int tx_halve(int low,int turned){
    u32 a=0x80,b=0x80; TXA(0x62)=0x8080; ticks(0xa3);
    for(u32 s=0x40;s;s>>=1){
        if(TX_PIN_UP)return -1;
        u32 set=TXA(0x8a)>>(low?14:15)&1,*v=low?&b:&a; *v=(set^(u32)turned?*v-s:*v+s)&255; TXA(0x62)=a<<8|b; ticks(0xa3);
    }
    return (int)(low?b:a);
}
static FAR void tx_zero(void){
    u32 row,w,n,t=TICKS; int z[4]={-1,-1,-1,-1}; tx_zero_ok=0; if(TX_PIN_UP)return;
    rf_words(420000000u,0,&row,&w,&n); const u16 *d=vco[row];
    wana(0xb2,0x2007); wana(0xb0,0x327);
    wana(0x92,0x37c0); wana(0x1c,(ra(0x1c)&0x3fff)|d[3]); wana(0x1a,(ra(0x1a)&0xff3f)|d[1]|d[4]); wana(0x1e,(ra(0x1e)&0xfffb)|d[2]);
    wana(0xcc,(w&255)<<8|(w>>8&255)); wana(0xce,(w>>16&255)<<8|w>>24); wana(0x90,n); wana(0x92,0xb7c0);
    TXA(0xb0)=0x337; u32 v=rd(0x5a)&0x7fff; wdig(0x5a,v&0xefff); TXD(0x5a)=v|0x9000; ticks(10); TXA(0xb2)=0x7f27;
    u32 k34=ra(0x34),k3c=ra(0x3c),k60=ra(0x60),kc0=ra(0xc0),kba=ra(0xba);
    TXA(0xba)=(kba&0x3ff)|0x3f<<10;                    /* Night asks for 2F while it searches, and on this chip that is 3F (table of tx_load; its recording says FC81); the curve is nought */
    wana(0xc0,kc0|0x200); wana(0x34,(k34&0xfff1)|10); wana(0x3c,k3c|0x800); wana(0x60,k60&0xfffb); u32 s=(k60&0xfff3)|0x100; wana(0x60,s); ticks(0xa3);
    z[0]=tx_halve(0,0); z[1]=tx_halve(1,0); s=(s&0xfeff)|8; wana(0x60,s); ticks(0xa3); z[2]=tx_halve(0,1); z[3]=tx_halve(1,1);
    TXA(0xb2)=0x2007; TXA(0xb0)=0x301; TXD(0x5a)=rd(0x5a)&0xefff; TXA(0xba)=kba&0x3ff;      /* off at once, then the rest */
    wana(0x34,k34); wana(0x3c,k3c); wana(0x60,k60); wana(0xc0,kc0); wana(0x64,ra(0x64)&0xf7ff);
    int ok=1; for(int i=0;i<4;i++){ tx_zero_seen[i]=(u32)z[i]; if(z[i]<0x40 || z[i]>0xc0)ok=0; }
    for(int i=0;i<2;i++){ int e=z[i]-z[i+2]; if(e>32 || e<-32)ok=0; }
    u32 a=0x80,b=0x80; if(ok){ a=(u32)(z[0]+z[2])/2-7; b=(u32)(z[1]+z[3])/2-6; }      /* 7 and 6: this revision of the chip (A1A24000 ends in 001) */
    if((W(0xa1a24000u)&0xfff)!=1)ok=0;
    wana(0x62,a<<8|b); tx_zero_seen[4]=ra(0x62); tx_zero_seen[5]=TICKS-t; if(TX_PIN_UP || ra(0x62)!=(a<<8|b))ok=0; tx_zero_ok=(u8)ok;
}
