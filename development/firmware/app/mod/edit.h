/* Editor of channels, zones and contacts on the settings block (0x18B68 bytes) in RAM. Pure: no address of the radio.
   Channel numbers and zones are 0-based, contacts 1-based (0 = none). Channel record n is channel n, packed; record 1023 is never touched.

   Every change takes a journal (0: none). The flash keeps the old block, so the journal lives in the store and is done again at every start:
     start    read the journal, then ed_note(), then ed_replay() before anything else writes into the block, also with an empty journal
     change   ed_channel() and so on, then ed_seal(), then put the journal into the store
   The journal carries two marks: `base`, that of the block it was made on, and `mark`, that of the block with all of it in. A mark covers what the editor shows
   of channels, zones and contacts.
   Quick settings of a channel that the application writes itself (power, width, tone, slot, colour code) are part of the mark. Either change them with ed_channel(),
   then they are in the journal and come back at the next start, or call ed_seal() after every such write and store the journal. Otherwise a block that the computer
   reads and writes back is not known again and ed_replay() says ED_OTHER. */
#ifndef EDIT_H
#define EDIT_H
#include <stdint.h>
#define ED_BLOCK    0x18B68u                             /* the block must be 4-byte aligned */
#define ED_CHANNELS 1023u                                /* record 1023 belongs to the firmware */
#define ED_ZONES    32u
#define ED_MEMBERS  32u
#define ED_CONTACTS 1024u
#define ED_IDMAX    16776415u                            /* the highest DMR number of a person or a group; the all-call has 16777215 */
enum { ED_NAME=16, ED_CNAME=15, ED_RNAME=15 };           /* most characters: channel or zone, contact (16 crash the old firmware), the radio's own name */
/* bad value, or (every change) the journal is damaged; no free place; there already; journal full; the last one stays; ed_replay has asked and nobody has answered. Below 0 nothing was changed */
enum { ED_BAD=-1, ED_FULL=-2, ED_EXISTS=-3, ED_JFULL=-4, ED_LAST=-5, ED_OTHER=-6 };
#define ED_POWERS 175u
enum { ED_FM=1, ED_DMR=3 };
enum { ED_PRIVATE=0x40, ED_GROUP=0x80, ED_ALL=0x20 };
#define ED_TONE(type,value) ((uint16_t)((type)<<14|(value)))                /* type 1 CTCSS (value Hz*10), 2 DCS, 3 DCS inverted (value = code); 0 = none */
typedef struct {
    uint32_t rx,tx; uint16_t tone_rx,tone_tx,contact;    /* tones: FM only; contact: DMR only */
    uint8_t mode,wide,high,cc,slot,group;                /* wide: 25 kHz (FM); slot 1 or 2; group: receive group list, 0 none */
    char name[17];                                       /* 1..16 printable ASCII, not only blanks */
    uint8_t power;                                       /* record +0x16, which the old firmware never reads: 0 = the global power, else 1 + the code of the application (at most ED_POWERS). Not in the journal yet */
} Chan;
typedef struct { uint16_t len; uint8_t base[4],mark[4],d[3600]; uint16_t missed,from; } Journal; /* store the first 10+len bytes; len 0 = empty. missed: entries ed_replay or ed_apply could not do */

int  ed_count(const uint8_t *b);                         /* number of channels */
int  ed_free(const uint8_t *b);                          /* first free channel number, ED_FULL if none */
int  ed_get(const uint8_t *b,unsigned n,Chan *c);        /* 0, ED_BAD if there is no channel n or it is neither FM nor DMR */
int  ed_channel(uint8_t *b,Journal *j,unsigned n,const Chan *c);            /* n == count: new one; n < count: change, what no page shows stays as it is. Returns n */
int  ed_replace(uint8_t *b,Journal *j,unsigned n,const Chan *c);            /* another channel on place n: the record becomes like a new one. Zones and lists that name place n keep it. Returns n */
int  ed_delete(uint8_t *b,Journal *j,unsigned n);        /* the LAST channel takes number n. Returns its old number L (L==n: nothing moved): a number kept elsewhere equal to n is gone, equal to L is now n. ED_FULL: 1024 channels */
int  ed_find_hz(const uint8_t *b,uint32_t hz,unsigned from);                /* next channel from `from` receiving on hz, or -1 */

int  ed_zones(const uint8_t *b);
int  ed_zone_has(const uint8_t *b,unsigned z,unsigned n);
int  ed_zone_put(uint8_t *b,Journal *j,unsigned z,unsigned n);              /* at the end; 0 also when it is there already */
int  ed_zone_out(uint8_t *b,Journal *j,unsigned z,unsigned n);
int  ed_zone_new(uint8_t *b,Journal *j,const char *name);                   /* returns its number */
int  ed_zone_name(uint8_t *b,Journal *j,unsigned z,const char *name);
int  ed_zone_delete(uint8_t *b,Journal *j,unsigned z);   /* only an empty one; the zones behind it move down by one */

/* A contact is its number and its kind: group 9 and private 9 are two */
int  ed_contacts(const uint8_t *b);
int  ed_contact_new(uint8_t *b,Journal *j,const char *name,uint32_t id,unsigned kind);          /* returns its number */
int  ed_contact_edit(uint8_t *b,Journal *j,unsigned c,const char *name,uint32_t id,unsigned kind);
int  ed_contact_delete(uint8_t *b,Journal *j,unsigned c);                   /* channels, group lists and one-touch calls let go of it */

int  ed_check(const uint8_t *b);                         /* 0 = consistent, else the number of the rule that fails (see edit.c) */
void ed_seal(const uint8_t *b,Journal *j);               /* call before the journal is stored: marks what the block looks like with all of it in */
/* > 0: the block is the one the journal was made on; so many entries are done again (put the journal into the store if it differs now).
   0: nothing to do, the journal is empty or the block has everything already: ed_forget() and store.
   ED_OTHER: the block is neither of the two, NOTHING was changed: ask APPLY (ed_apply) or FORGET (ed_forget); until then every change is refused with ED_OTHER.
   ED_BAD: the journal is damaged, ed_forget(); until then every change is refused */
int  ed_replay(uint8_t *b,Journal *j);
int  ed_apply(uint8_t *b,Journal *j);                    /* the journal on whatever block this is. Returns the entries done, j->missed the others; store it: the next start does the same without asking */
void ed_forget(Journal *j);
int  ed_changes(const Journal *j);                       /* channel entries in the journal, for the head of LIST */

/* The old firmware takes the running channel, zone and place in the zone from the block BEFORE the replay and keeps them outside of it: context +0x70, context +0x72 and 820627c2.
   Beyond the end they make its zone key read contacts as zones. So: ed_note() before ed_replay, ed_apply, ed_delete and ed_zone_delete, ed_noted() afterwards, and write all three. */
void ed_note(const uint8_t *b,unsigned n,unsigned z);    /* remembers the content of channel n and the name of zone z; one that the replay renames is still found */
int  ed_noted(const uint8_t *b,unsigned *z,unsigned *place);                /* the number the channel has now, *z that of the zone, *place of the channel in it; each 0 when it is gone */
#endif
