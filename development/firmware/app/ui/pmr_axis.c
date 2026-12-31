#include "spectrum.h"
#include "parts.h"
/* The 200 kHz PMR446 raster has a centre every ten columns.
   Do not relabel an arbitrary sweep or touch the 64 measured rows. */
int pmr_axis(const SpecView *s){
    const View *v=s->v;
    if(s->view!=SPEC_FALL || v->left!=446000000u || v->step!=1250)return 0;
    static const uint16_t glyph[]={0x7b6f,0x2492,0x73e7,0x73cf,0x5bc9,0x79cf,0x79ef,0x7249,0x7bef,0x7bcf};
    for(int n=1;n<=16;n++){
        int x=n*10-5;
        for(int j=n>=10;j>=0;j--){
            unsigned bits=glyph[j?1:n%10];
            int a=x-(n>=10?3:1)+(n>=10 && !j?4:0);
            for(int y=46;y>=42;y--)for(int k=2;k>=0;k--,bits>>=1)
                if(bits&1)fb[y*160+a+k]=C_FG;
        }
        fb[48*160+x]=C_CY;
    }
    if(s->mark>=0)rect(BOX(s->mark,47,1,4),C_OR);
    if(s->cursor>=0 && s->cursor!=s->mark)rect(BOX(s->cursor,47,1,4),C_FG);
    return 1;
}
