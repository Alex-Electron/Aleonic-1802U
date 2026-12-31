#ifndef SMART155_H
#define SMART155_H
#include <stdint.h>
/* Input sorted by frequency, contiguous equal frequencies form a unit.
 * group bits are indexed by list position, not channel ID. The caller
 * marks the first member of an RF unit if any member has priority.
 * Two priority units then one ordinary unit. No RF unit is split.
 * Scratch must have count elements and not overlap the input. */
static void smart_order(uint16_t *items,unsigned count,const uint8_t *group,
                        const uint8_t *start,uint16_t *scratch){
    unsigned cursor[2]={0,0},out=0;
    while(out<count){
        for(unsigned slot=0;slot<3;slot++){
            unsigned lane=slot<2,i=cursor[lane];
            while(i<count && ((group[i>>3]>>(i&7))&1u)!=lane){
                do i++; while(i<count && !((start[i>>3]>>(i&7))&1u));
            }
            if(i<count){
                do scratch[out++]=items[i++];
                while(i<count && !((start[i>>3]>>(i&7))&1u));
            }
            cursor[lane]=i;
        }
    }
    for(unsigned i=0;i<count;i++)items[i]=scratch[i];
}
#endif
