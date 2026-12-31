#ifndef SATUI_H
#define SATUI_H
#include "sat155.h"
enum { SU_NEXT=10, SU_PREV, SU_OK, SU_STAR, SU_HASH, SU_EXIT };
enum { SU_EMPTY, SU_DATE, SU_SITE, SU_PASS, SU_EXPIRED, SU_LEAVE };
typedef struct {
    const uint8_t *plan;
    uint32_t start,end,count,index,utc,anchor,day,input;
    int32_t site[3];
    unsigned char mode,digits,error,armed,radio_view,alert,notified,record;
} SatUI;
void su_open(SatUI *,const uint8_t *,uint32_t);
void su_key(SatUI *,unsigned,uint32_t);
uint32_t su_target(SatUI *,uint32_t);
void su_draw(const SatUI *);
#endif
