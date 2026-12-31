/* The state of Aleonic in the flash chip: a ring of 16 sectors, one record of at most 240 bytes in each page. Only the module uses this place: Night never writes below 0x357000.
   Erases happen at the start alone, before Night's second stage; while the radio is in use a page is filled in one command, as Night does it all the time. */
#ifndef KEEP_H
#define KEEP_H
#ifndef NIGHT_H
typedef unsigned u32; typedef unsigned char u8;
#endif
#define KEEP_FIRST   0x2f0000u
#define KEEP_SECTORS 12u                               /* 16 up to Own09 and in 0.36A: started once, those take the place of the journal behind it too, and it is lost */
#define KEEP_PAGES   (KEEP_SECTORS*16u)
#define KEEP_ROOM    176u                               /* free pages that a start provides for */
#define KEEP_MAX     240u
int  keep_start(void);                                 /* finds the newest record and makes room; returns the number of free pages ahead */
const void *keep_get(u32 *n);                          /* newest record, 0 = none */
int  keep_put(const void *p,u32 n,int last);           /* 1 = written and read back. The last free page is kept for `last`, when the radio is being switched off */
u32  keep_left(void);                                  /* free pages ahead */
/* The journal of the editor (edit.h): channels, zones and contacts changed on the radio. Four sectors of their own behind the log of the state, one version in each; the newest is never erased,
   so a power failure costs at most the last change. Night's block of channels is not written to */
#define BOOK_FIRST   0x2fc000u
#define BOOK_SECTORS 4u
#define BOOK_MAX     4080u
u32  book_start(void *to,u32 room);                    /* at the start: newest version into `to`, its length or 0; the other sectors are erased */
int  book_put(const void *p,u32 n);                    /* 1 = written and read back. May erase a sector, up to 0.3 s */
/* given by the surroundings; both check the address again */
u32  chip_word(u32 a);
void chip_page(u32 a,const u32 *p,u32 words);
void chip_erase(u32 a);
void chip_lock(void);
#endif
