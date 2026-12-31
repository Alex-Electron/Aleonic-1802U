#include "sms.h"
static unsigned be16(const uint8_t *p){ return (unsigned)p[0]<<8|p[1]; }
static uint32_t id(const uint8_t *p){ return (uint32_t)p[0]<<16|(uint32_t)p[1]<<8|p[2]; }
void sms_clear(Sms *s){ s->blocks=s->got=s->waits=0; }
static unsigned crc9(const uint8_t *d,int n,unsigned serial){
    unsigned r=0; for(int i=0;i<n+1;i++){ unsigned v=i<n?d[i]:serial<<1; for(int k=7;k>=(i<n?0:1);k--){ r=r<<1|(v>>k&1); if(r&512)r^=0x259; } }
    for(int k=0;k<9;k++){ r<<=1; if(r&512)r^=0x259; } return r^0x1ff;
}
static int right(const uint8_t *d,unsigned n){           /* the last four octets against all the others; in each pair the second octet comes first */
    uint32_t r=0; for(unsigned i=0;i<n-4;i++){ r^=(uint32_t)d[i^1]<<24; for(int k=0;k<8;k++)r=r<<1^(r>>31?0x04c11db7u:0); }
    return d[n-4]==(r&255) && d[n-3]==(r>>8&255) && d[n-2]==(r>>16&255) && d[n-1]==r>>24;
}
static void letters(SmsText *o,const uint8_t *p,int n,int wide,int low){      /* wide: 16 bits a letter; low: lower half first */
    o->length=0; for(int i=0;i+wide<n && o->length<SMS_TEXT;i+=1+wide){ unsigned c=!wide?p[i]:low?(unsigned)p[i+1]<<8|p[i]:be16(p+i); if(!c)break; if(c!=0xfeff)o->text[o->length++]=(uint16_t)c; }
    while(o->length && o->text[o->length-1]<=32)o->length--;
}
static int zeros(const uint8_t *p,int n,int at){ int z=0,k=0; for(int i=at;i<n && k<24;i+=2,k++)z+=!p[i]; return k?z*8/k:0; }
/* the user's part of the packet */
static int find(const Sms *s,SmsText *o,int n){
    const uint8_t *p=s->data;
    if(s->kind==13){                                     /* defined short data: the header names the letters */
        unsigned f=s->format; if(f==2){ o->length=0; for(int i=0;(i+1)*7<=n*8 && o->length<SMS_TEXT;i++){ unsigned c=0; for(int k=i*7;k<i*7+7;k++)c=c<<1|(p[k>>3]>>(7-(k&7))&1); if(!c)break; o->text[o->length++]=(uint16_t)c; } return o->length>0; }
        if(f<2 || f==18 || f>21)return 0;
        letters(o,p,n,f>18,f==21); return o->length>0;
    }
    if(s->kind!=2 && s->kind!=3)return 0;
    unsigned port=0; int at=0;
    if(s->sap==3 && n>5){                                /* packed: identification, networks, port numbers 1 = 5016 text, 2 = 5017 place; 0: written out after them */
        unsigned a=p[3]&127,b=p[4]&127; at=5; if(!a){ port=be16(p+at); at+=2; } if(!b){ port=be16(p+at); at+=2; } if(a==1 || b==1)port=5016; if(b==2)port=5017;
    }else if(n>28 && p[0]>>4==4 && p[9]==17){ int h=(p[0]&15)*4,all=(int)be16(p+2); if(all<=n && all>h+8)n=all; port=be16(p+h+2); at=h+8; }
    if(port==5017 || port==4001 || port==4005)return 0;   /* place, sign-on of a dispatcher */
    if(at>n)return 0;
    for(int i=at;i+4<=n && i<at+48;i++){                  /* every maker begins the text with an empty line */
        if(!p[i] && p[i+1]==13 && !p[i+2] && p[i+3]==10){ letters(o,p+i+4,n-i-4,1,0); return o->length>0; }
        if(p[i]==13 && !p[i+1] && p[i+2]==10 && !p[i+3]){ letters(o,p+i+4,n-i-4,1,1); return o->length>0; }
    }
    if(port==4007 && n>at+6){ at+=4+p[at+3]; while(at<n && p[at]&0x80)at++; if(at<n)at++; }                /* text service of the first kind: length, marks, address, number, letters */
    else if(port!=5016)return 0;
    if(at>=n)return 0;
    int b=zeros(p,n,at),l=zeros(p,n,at+1); letters(o,p+at,n-at,1,l>b); return o->length>0;
}
/* B.2.4: 49 steps of eight states; the best way through all of them, by counting wrong bits */
int sms_trellis(const uint8_t raw[25],uint8_t out[18]){
    static const uint8_t next[8][8]={{0,8,4,12,2,10,6,14},{4,12,2,10,6,14,0,8},{1,9,5,13,3,11,7,15},{5,13,3,11,7,15,1,9},{3,11,7,15,1,9,5,13},{7,15,1,9,5,13,3,11},{2,10,6,14,0,8,4,12},{6,14,0,8,4,12,2,10}};
    static const uint8_t point[16]={2,10,7,15,14,6,11,3,13,5,8,0,1,9,4,12};      /* two dibits as four bits: +1 00, +3 01, -1 10, -3 11 */
    static const uint8_t from[4]={0,13,25,37}; uint16_t cost[8],now[8]; uint8_t back[49][8];
    for(int i=0;i<8;i++)cost[i]=i?999:0;
    for(int i=0;i<49;i++){
        unsigned v=0; for(int j=0;j<2;j++){ int e=2*i+j,row=(e&7)>>1,at=(from[row]+(e>>3))*2+(e&1); unsigned y=at<96?raw[at>>2]>>(6-2*(at&3)):raw[24]>>(2-2*(at&1)); v=v<<2|(y&3); }
        for(int t=0;t<8;t++)now[t]=9999;
        for(int s=0;s<8;s++)for(int t=0;t<8;t++){ unsigned x=v^point[next[s][t]],c=cost[s]+(x&1)+(x>>1&1)+(x>>2&1)+(x>>3); if(c<now[t]){ now[t]=(uint16_t)c; back[i][t]=(uint8_t)s; } }
        for(int t=0;t<8;t++)cost[t]=now[t];
    }
    int t=0,wrong=cost[0]; for(int i=0;i<18;i++)out[i]=0;
    for(int i=48;i>=0;i--){ if(i<48)for(int k=0;k<3;k++)if(t>>(2-k)&1)out[(3*i+k)>>3]|=(uint8_t)(128>>((3*i+k)&7)); t=back[i][t]; }
    return wrong;
}
int sms_burst(Sms *s,int type,const uint8_t *b,int bad,SmsText *o){
    uint8_t w[24];
    if(type==6){
        if(bad)return 0;
        unsigned k=b[0]&15,n; if(k==15){ if(s->blocks>s->got+1)s->blocks--; return 0; }      /* a maker's second header: counted with the blocks, holds nothing for us */
        s->blocks=0; if(k!=2 && k!=3 && k!=13)return 0;
        n=k==13?(b[0]>>4&3u)<<4|(b[1]&15u):b[8]&127u; if(!n || n>63)return 0;
        s->blocks=(uint8_t)n; s->got=0; s->have[0]=s->have[1]=0; s->kind=(uint8_t)k; s->sap=b[1]>>4; s->confirmed=k==3; s->group=b[0]>>7; s->to=id(b+2); s->from=id(b+5);
        s->format=b[8]>>2; s->pad=(uint16_t)(k==13?b[9]>>3:(b[0]&16)|(b[1]&15)); s->type=0; s->waits=0; return 0;
    }
    if(!s->blocks || (type!=7 && type!=8 && type!=10) || (s->type && s->type!=type))return 0;
    if(!s->type){ s->type=(uint8_t)type; s->each=(uint8_t)((type==7?12:type==8?18:24)-2*s->confirmed); }
    if(type==8){ sms_trellis(b,w); b=w; }
    /* the second processor has checked the 9 bits already: it leaves 189 there for a right block, whatever was sent */
    unsigned at=s->got; if(s->confirmed){ unsigned c=(unsigned)(b[0]&1)<<8|b[1]; at=b[0]>>1; if(at>=s->blocks || ((c!=0x189 || type!=7) && crc9(b+2,s->each,at)!=(c^(type==7?0x0f0:type==8?0x1ffu:0x10fu)))){ s->waits++; goto end; } }
    if(!(s->have[at>>5]>>(at&31)&1)){ for(unsigned i=0;i<s->each;i++)s->data[at*s->each+i]=b[2*s->confirmed+i]; s->have[at>>5]|=1u<<(at&31); s->got++; }
end:
    if(s->got<s->blocks){ if(s->waits>s->blocks)s->blocks=0; return 0; }
    unsigned n=(unsigned)s->blocks*s->each; s->blocks=0; o->from=s->from; o->to=s->to; o->group=s->group; o->whole=(uint8_t)right(s->data,n);
    if(!o->whole)return 2;                               /* one wrong bit may be any letter or number: nothing is shown */
    int user=(int)n-4-(int)s->pad; if(user<1)return 2; return find(s,o,user)?1:2;
}
int sms_plain(const uint16_t *t,int n,char *out,int room){
    static const uint16_t more[]={0x401,0x451,0x406,0x456,0x407,0x457,0x404,0x454,0x490,0x491};      /* codes 192 on, as tools/bake.py has them */
    static const char de[]="AEOEUEaeoeuess"; int k=0;
    for(int i=0;i<n && k<room-2;i++){
        unsigned c=t[i]; if(c==13)continue; if(c==10 || c==9 || c==0xa0)c=32;
        if(c>=32 && c<127){ out[k++]=(char)c; continue; }
        if(c>=0x410 && c<0x450){ out[k++]=(char)(c-0x410+128); continue; }
        int m=0; while(m<10 && more[m]!=c)m++; if(m<10){ out[k++]=(char)(192+m); continue; }
        const char *u=0;
        if(c==0xc4 || c==0xd6 || c==0xdc)u=de+(c==0xc4?0:c==0xd6?2:4);
        else if(c==0xe4 || c==0xf6 || c==0xfc || c==0xdf)u=de+(c==0xe4?6:c==0xf6?8:c==0xfc?10:12);
        if(u){ out[k++]=u[0]; out[k++]=u[1]; continue; }
        out[k++]=c==0x2013 || c==0x2014?'-':c==0x2019 || c==0x2018?'\'':c==0x201c || c==0x201d || c==0x201e || c==0xab || c==0xbb?'"':'?';
    }
    out[k]=0; return k;
}
