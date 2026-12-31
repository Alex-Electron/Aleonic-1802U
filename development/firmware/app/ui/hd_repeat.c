/* The 64-row spectrum ring is in uncached memory. */
void hd_repeat(unsigned char *base,unsigned top){
    unsigned char *src=base+160*top,*dst=base+160*((top+63)&63);
    for(unsigned x=0;x<160;x++)dst[x]=src[x];
}
