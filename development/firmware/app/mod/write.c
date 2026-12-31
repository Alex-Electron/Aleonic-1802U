#include "write.h"
/* digits 0..9, then the digit itself at the end. Cyrillic: as on the telephones with these letters */
static const char latin[10][12]={" 0",".,?!:-/()+1","ABC2","DEF3","GHI4","JKL5","MNO6","PQRS7","TUV8","WXYZ9"};
static const char rus[8][8]={"\200\201\202\2032","\204\205\300\206\2073","\210\211\212\2134","\214\215\216\2175","\220\221\222\2236","\224\225\226\2277","\230\231\232\2338","\234\235\236\2379"};
static const char *keys(unsigned set,unsigned d){ return (set==WR_RUS || set==WR_RUS_LOWER) && d>1?rus[d-2]:latin[d]; }
static char small(char c){ unsigned v=(uint8_t)c; return (char)(v>='A' && v<='Z'?v+32:v>=128 && v<160?v+32:v==192?193:v); }
static char taken(const Write *w){ char c=keys(w->set,w->key-1u)[w->tap]; return w->set==WR_LOWER || w->set==WR_RUS_LOWER?small(c):c; }
void write_start(Write *w){ w->len=0; w->s[0]=0; w->set=WR_UPPER; w->key=w->tap=0; w->at=0; }
int write_tick(Write *w,uint32_t now){ if(!w->key || now-w->at<WRITE_WAIT)return 0; w->key=0; return 1; }
static void add(Write *w,char c){ w->s[w->len++]=c; w->s[w->len]=0; }
void write_digit(Write *w,unsigned d,uint32_t now){
    if(d>9)return;
    write_tick(w,now); if(w->set==WR_DIGITS){ w->key=0; if(w->len<WRITE_MAX)add(w,(char)('0'+d)); return; }
    if(w->key==d+1){ w->tap=keys(w->set,d)[w->tap+1]?(uint8_t)(w->tap+1):0; w->s[w->len-1]=taken(w); w->at=now; return; }
    w->key=0; if(w->len==WRITE_MAX)return;
    w->key=(uint8_t)(d+1); w->tap=0; add(w,taken(w)); w->at=now;
}
void write_set(Write *w){ w->key=0; w->set=(uint8_t)((w->set+1)%WR_SETS); }
int write_back(Write *w){ w->key=0; if(!w->len)return 0; w->s[--w->len]=0; return 1; }
const char *write_group(const Write *w,unsigned *t){ *t=w->tap; return w->key?keys(w->set,w->key-1u):""; }
int write_plain(const Write *w,uint16_t *out){
    int n=w->len; while(n && w->s[n-1]==' ')n--;
    for(int i=0;i<n;i++){ unsigned v=(uint8_t)w->s[i]; out[i]=(uint16_t)(v<128?v:v<192?v-128+0x410:v==192?0x401:0x451); }
    return n;
}
