#include "keep.h"
#define MAGIC 0x53484b31u                              /* "SHK1" */
typedef struct { u32 magic,seq,n,crc; } Tag;           /* crc: over the first three words and the data */
static u32 newest=KEEP_PAGES,number,next,ahead;            /* place of the newest record, its number, the next free sheet, how many are free from there on */
static u32 sheet[64];
#define AT(k) (KEEP_FIRST+(k)*256u)
static u32 mix(u32 c,u32 w){ c^=w; for(u32 i=0;i<32;i++)c=(c>>1)^(0xedb88320u&-(c&1)); return c; }
static u32 load(u32 k){                                /* the page into `page`; its number if the record is sound, else 0 */
    Tag *t=(Tag*)sheet; for(u32 i=0;i<64;i++)sheet[i]=chip_word(AT(k)+4*i);
    if(t->magic!=MAGIC || !t->seq || t->n>KEEP_MAX)return 0;
    u32 c=~0u; for(u32 i=0;i<3;i++)c=mix(c,sheet[i]); for(u32 i=0;i<(t->n+3)/4;i++)c=mix(c,sheet[4+i]);
    return ~c==t->crc?t->seq:0;
}
static int blank(u32 k){ for(u32 i=0;i<64;i++)if(chip_word(AT(k)+4*i)!=~0u)return 0; return 1; }
int keep_start(void){
    newest=KEEP_PAGES; number=0; for(u32 k=0;k<KEEP_PAGES;k++){ u32 s=load(k); if(s && (newest==KEEP_PAGES || s>number)){ newest=k; number=s; } }
    u32 k=newest==KEEP_PAGES?0:newest+1; if(newest==KEEP_PAGES)number=0;
    for(;k&15 && !blank(k);k++);                       /* pages behind the newest record that a power failure has spoilt */
    next=k%KEEP_PAGES; ahead=(16-(k&15))&15;            /* what is left in its own sector */
    if(k&15)for(u32 i=k+1;i&15;i++)if(!blank(i)){ next=(k|15)+1; next%=KEEP_PAGES; ahead=0; break; }
    for(u32 s=((k+15)&~15u)%KEEP_PAGES;ahead<KEEP_ROOM;s=(s+16)%KEEP_PAGES){
        if(newest!=KEEP_PAGES && s>>4==newest>>4)break;      /* never the sector with the newest record */
        u32 bad=0; for(u32 i=0;i<16;i++)bad|=!blank(s+i);
        for(u32 t=0;bad && t<2;t++){ chip_erase(AT(s)); bad=0; for(u32 i=0;i<16;i++)bad|=!blank(s+i); }
        if(bad)break;
        ahead+=16;
    }
    return (int)ahead;
}
u32 keep_left(void){ return ahead; }
const void *keep_get(u32 *n){ if(newest==KEEP_PAGES || !load(newest))return 0; *n=sheet[2]; return sheet+4; }
int keep_put(const void *p,u32 n,int last){
    if(n>KEEP_MAX)return 0;
    for(u32 t=0;t<2 && ahead>(last?0u:1u);t++){
        Tag *h=(Tag*)sheet; u32 k=next,w=(n+3)/4,c=~0u; for(u32 i=0;i<64;i++)sheet[i]=~0u;
        h->magic=MAGIC; h->seq=number+1; h->n=n; for(u32 i=0;i<n;i++)((u8*)(sheet+4))[i]=((const u8*)p)[i];
        for(u32 i=0;i<3;i++)c=mix(c,sheet[i]); for(u32 i=0;i<w;i++)c=mix(c,sheet[4+i]);
        h->crc=~c; chip_page(AT(k),sheet,4+w); next=(next+1)%KEEP_PAGES; ahead--;
        if(load(k)==number+1){ newest=k; number++; return 1; }
        number++;                                         /* a page that did not take it is left behind; its number is not used twice */
    }
    return 0;
}

/* ---- the journal of the editor ---- */
#define BOOK 0x42484b31u
static u32 book_at=BOOK_SECTORS,book_no;                /* sector and number of the newest version */
#define BAT(s) (BOOK_FIRST+(s)*4096u)
static u32 book_sum(u32 s,u32 *n){                     /* its number, 0 = not sound */
    u32 a=BAT(s),c=~0u; if(chip_word(a)!=BOOK || !chip_word(a+4) || (*n=chip_word(a+8))>BOOK_MAX)return 0;
    for(u32 i=0;i<3;i++)c=mix(c,chip_word(a+4*i));
    for(u32 i=0;i<(*n+3)/4;i++)c=mix(c,chip_word(a+16+4*i));
    return ~c==chip_word(a+12)?chip_word(a+4):0;
}
static int book_blank(u32 s){ for(u32 i=0;i<1024;i++)if(chip_word(BAT(s)+4*i)!=~0u)return 0; return 1; }
u32 book_start(void *to,u32 room){
    u32 len=0,n; book_at=BOOK_SECTORS; book_no=0;
    for(u32 s=0;s<BOOK_SECTORS;s++){ u32 q=book_sum(s,&n); if(q>book_no){ book_no=q; book_at=s; len=n; } }
    for(u32 s=0;s<BOOK_SECTORS;s++)if(s!=book_at && !book_blank(s))chip_erase(BAT(s));
    if(len>room)return 0;
    for(u32 i=0;i<len;i++)((u8*)to)[i]=(u8)(chip_word(BAT(book_at)+16+(i&~3u))>>8*(i&3));
    return len;
}
int book_put(const void *p,u32 n){
    if(n>BOOK_MAX)return 0;
    u32 s=book_at==BOOK_SECTORS?BOOK_SECTORS-1:book_at,no=book_no;
    for(u32 t=1;t<BOOK_SECTORS;t++){
        s=(s+1)%BOOK_SECTORS; if(s==book_at)return 0;
        if(!book_blank(s)){ chip_erase(BAT(s)); chip_lock(); if(!book_blank(s))continue; }
        u32 w=(n+3)/4,c=~0u,m; no++;
#define WORD(i) ({ u32 v_=0; for(u32 b_=0;b_<4;b_++)v_|=(u32)(4*(i)+b_<n?((const u8*)p)[4*(i)+b_]:255)<<8*b_; v_; })
        c=mix(mix(mix(c,BOOK),no),n); for(u32 i=0;i<w;i++)c=mix(c,WORD(i));
        for(u32 i=0;i<w+4;){ u32 k=0,at=BAT(s)+4*i; for(;k<64 && i<w+4;k++,i++)sheet[k]=i==0?BOOK:i==1?no:i==2?n:i==3?~c:WORD(i-4); chip_page(at,sheet,k); }
        if(book_sum(s,&m)==no && m==n){ book_at=s; book_no=no; return 1; }
    }
    return 0;
}
