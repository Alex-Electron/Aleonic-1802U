/* Pieces of pages.c that a page in another file needs: the top line, the bottom line, numbers. Not for app.c, which has names of its own */
#ifndef PARTS_H
#define PARTS_H
#include "pages.h"
#define ALWAYS 0x10000                                 /* page_head: the tag colour c also when the caller gave one */
void page_head(const Head*,int c);
void page_foot(const Pair*);
char *page_mhz(char*,uint32_t hz);                     /* "MMM.kkk"; returns the two digits of 10 Hz, which are left two places behind it */
char *page_level(char*,int dbm);                       /* "-73", or "--" for NO_LEVEL */
#endif
