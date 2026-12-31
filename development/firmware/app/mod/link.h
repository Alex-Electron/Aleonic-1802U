/* A computer on the programming cable. The old firmware serves it by itself; this only watches what it does */
#ifndef LINK_H
#define LINK_H
#include "night.h"
enum { LINK_NO,LINK_READ,LINK_DONE,LINK_BROKEN,LINK_WRITE };      /* DONE and BROKEN stay for 1.5 s, WRITE until the restart */
extern u8 link_talk;                                   /* 1: our own lines may go out on the cable */
int  link_poll(u32 now);
u32  link_percent(void);
void link_night(void);                                 /* restart into the old firmware alone; does not come back */
#endif
