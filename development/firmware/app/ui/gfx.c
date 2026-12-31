#include "gfx.h"
uint16_t fb[W_*H_] __attribute__((aligned(4)));
void rect(uint32_t p,uint16_t c){
    unsigned x0=p>>24,y=p>>16&255,x1=x0+(p>>8&255),y1=y+(p&255);
    if(x1>W_)x1=W_;
    if(y1>H_)y1=H_;
    for(;y<y1;y++)for(unsigned x=x0;x<x1;x++)fb[y*W_+x]=c;
}
uint16_t mix(unsigned b,unsigned f,unsigned k){
    const unsigned m=0x07e0f81f;                      /* green moved to the upper half: all three fields in one multiplication */
    b=(b|b<<16)&m; f=(f|f<<16)&m;
    b=(b+((f-b)*k>>5))&m;
    return (uint16_t)(b|b>>16);
}
#include "kern_rows.h"
static int kern(int a,int b){
    if((a|b)&128)return 0;
    for(unsigned i=kern_start[a];;i++){
        unsigned r=kern_row[i].right;
        if((r&127)==(unsigned)b)return kern_row[i].delta;
        if(r&128)break;
    }
    return 0;
}
static inline unsigned two(const uint8_t *b,unsigned n){ return (b[n>>3]<<8|b[(n>>3)+1])>>(14-(n&7))&3; }   /* two bits from bit n on */
static inline void dot(unsigned x,unsigned y,uint16_t c,unsigned a){
    if(a && x<W_ && y<H_){ uint16_t *q=fb+y*W_+x; *q=mix(*q,c,a*43>>2); }
}
static __attribute__((noinline)) void glyph(const Font *f,unsigned i,unsigned x,unsigned y,uint16_t c){
    extern void unpack_ui(void); unpack_ui();
    const uint8_t *b=f->bits;
    const Glyph g=f->g[i];
    if(y+8>=H_+48)return;                              /* only measured */
    while(i--)b+=*b;
    x+=(unsigned)g.x; y-=g.up;
    for(unsigned n=8,row=0,r=g.h;r--;y++){
        if(!(two(b,n++)&2)){ row=n; n+=2*g.w; }
        for(unsigned k=0;k<g.w;k++)dot(x+k,y,c,two(b,row+2*k));
    }
}
int put(int font,int from,int y,const char *s,uint16_t c,int end){
    const Font *f=fonts+font;
    unsigned x=(unsigned)from;                         /* no overflow, whatever comes in */
    int before=0;
    if(s)while(*s){
        int ch=(uint8_t)*s++;
        unsigned i=(unsigned)(ch-f->first),adv;
        if(i>=f->count || !(adv=f->g[i].adv))continue;
        x+=(unsigned)(kern(before,ch)*f->kern);
        if((int)(x+adv)>end)break;
        glyph(f,i,(unsigned)((int)(x+32)>>6),(unsigned)y,c);
        x+=adv; before=ch;
    }
    return (int)x;
}
int text(uint32_t p,const char *s,uint16_t c){
    int f=p>>26&7,align=p>>24&3,x=(p>>16&255)*64+(p>>24&32),max=(p&255)*64;
    if(align!=LEFT){
        int w=put(f,0,NOWHERE,s,0,max);
        if(align==MID)w/=2;
        x-=(w+32)&~63;
    }
    return (put(f,x,p>>8&255,s,c,x+max)-x+32)>>6;
}
int width(int f,const char *s){ return text(AT(f,LEFT,0,NOWHERE,255),s,0); }
char *decimal(char *p,unsigned v,int digits,unsigned point){
    unsigned k=1;
    while(--digits>0 || v/k>9)k*=10;
    for(;k;k/=10){
        *p++=(char)('0'+v/k%10);
        if(k==point)*p++='.';
    }
    *p=0;
    return p;
}
char *dec(char *p,unsigned v,int digits){ return decimal(p,v,digits,0); }
uint16_t ramp(const uint16_t *c,int k,int n){
    if(k<0)k=0;
    k=k<n?k*160/n:159;
    return mix(c[k>>5],c[(k>>5)+1],k&31);
}
const uint16_t warm[]={RGB(0x1E5B78),RGB(0x2FA7B8),RGB(0x59E07A),RGB(0xF2D640),RGB(0xFF9A1F),RGB(0xFF5A4A)};
static const uint16_t deep[]={RGB(0x02060A),RGB(0x0B2A40),RGB(0x157A8C),RGB(0x59E07A),RGB(0xF2D640),RGB(0xFF5A4A)};
uint16_t heat(int16_t dbm){ return ramp(warm,dbm+118,58); }
uint16_t fall(int16_t dbm){ return ramp(deep,dbm+120,62); }
