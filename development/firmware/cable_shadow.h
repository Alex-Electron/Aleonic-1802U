/* Private to chip.c. Cable mode only. keep_start scans once, then keep_put
   appends to verified blank pages, reads back and keep_get uses the newest.
   Keep the preceding page too while checking the new one. Retired entries
   remain nonblank but invalid: this is NOT a raw journal dump interface.
   The editor can revisit any sector so it retains a complete shadow. */
static u32 book_copy[BOOK_SECTORS*1024], recent[2][64], address[2];
static u32 erased,slot;
static u8 retired[KEEP_PAGES];
_Static_assert(KEEP_SECTORS<=32 && KEEP_PAGES==KEEP_SECTORS*16,"sector mask");
static u32 shadow_word(u32 a){
    if(a>=BOOK_FIRST)return book_copy[(a-BOOK_FIRST)/4];
    u32 page=(a-KEEP_FIRST)/256;
    for(u32 j=0;j<2;j++)if(address[j]==(a&~255u))return recent[j][(a&255)/4];
    if(retired[page])return 0;
    return erased&(1u<<(page/16))?~0u:W(0xa8000000u+a);
}
static void shadow_page(u32 a,const u32 *p,u32 words){
    if(!words)return;
    u32 *dst;
    if(a>=BOOK_FIRST)dst=book_copy+(a-BOOK_FIRST)/4;
    else {
        u32 j=0;
        if(address[0]!=a && address[1]!=a){
            j=slot; slot^=1;
            for(u32 i=0;i<64;i++)recent[j][i]=shadow_word(a+4*i);
            address[j]=a;
            retired[(a-KEEP_FIRST)/256]=1;
        }else j=address[1]==a;
        dst=recent[j];
    }
    for(u32 i=0;i<words;i++)dst[i]&=p[i];
}
static void shadow_erase(u32 a){
    if(a>=BOOK_FIRST){
        for(u32 i=0;i<1024;i++)book_copy[(a-BOOK_FIRST)/4+i]=~0u;
    }else{
        erased|=1u<<((a-KEEP_FIRST)/4096);
        for(u32 i=0;i<16;i++)retired[(a-KEEP_FIRST)/256+i]=0;
        for(u32 j=0;j<2;j++)if((address[j]&~4095u)==a)address[j]=0;
    }
}
