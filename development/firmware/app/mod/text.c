#include "text.h"
/* digit 1..9: capitals as they follow each other on a telephone, then the digit */
static const char keys[9][6]={".-/1","ABC2","DEF3","GHI4","JKL5","MNO6","PQRS7","TUV8","WXYZ9"};

void text_start(Text *t,const char *s,unsigned max){
    unsigned n=0; t->max=(uint8_t)(max<TEXT_MAX?max:TEXT_MAX); for(;n<t->max && s[n];n++)t->s[n]=s[n];
    t->s[n]=0; t->len=t->cur=(uint8_t)n; t->set=SET_UPPER; t->key=t->tap=0; t->at=0;
}
static char shown(const Text *t){ char c=keys[t->key-1][t->tap]; return t->set==SET_LOWER && c>='A' && c<='Z'?(char)(c+32):c; }
static void insert(Text *t,char c){
    if(t->len==t->max)return;
    for(int i=++t->len;i>t->cur;i--)t->s[i]=t->s[i-1];
    t->s[t->cur++]=c;
}
int text_tick(Text *t,uint32_t now){ if(!t->key || now-t->at<TEXT_WAIT)return 0; t->key=0; return 1; }
int text_key(Text *t,unsigned k,uint32_t now){
    text_tick(t,now);
    if(k>=1 && k<=9 && t->set!=SET_DIGITS){
        if(t->key==k){ t->tap=keys[k-1][t->tap+1]?(uint8_t)(t->tap+1):0; t->s[t->cur-1]=shown(t); }
        else{
            t->key=0; if(t->len==t->max)return TEXT_MORE;
            t->key=(uint8_t)k; t->tap=0; insert(t,shown(t));
        }
        t->at=now; return TEXT_MORE;
    }
    t->key=0;
    if(k<=9)insert(t,(char)(k?'0'+k:t->set==SET_DIGITS?'0':' '));
    else if(k==TK_STAR)insert(t,'-');
    else if(k==TK_HASH)t->set=(uint8_t)(t->set==SET_DIGITS?SET_UPPER:t->set+1);
    else if(k==TK_UP){ if(t->cur<t->len)t->cur++; }
    else if(k==TK_DOWN){ if(t->cur)t->cur--; }
    else if(k==TK_EXIT){ if(t->cur){ for(int i=--t->cur;i<t->len;i++)t->s[i]=t->s[i+1]; t->len--; } }
    else if(k==TK_EXIT_HELD)return TEXT_LEAVE;
    else if(k==TK_MENU){ while(t->len && t->s[t->len-1]==' ')t->s[--t->len]=0; if(t->cur>t->len)t->cur=t->len; return TEXT_DONE; }
    return TEXT_MORE;
}
const char *text_group(const Text *t,unsigned *taken){ *taken=t->tap; return t->key?keys[t->key-1]:""; }
