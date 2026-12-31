/* Flash plan of a permanent installation. Free in this radio: 0x2B2000..0x356FFF.
   The start part lies in sector 0x3F000, in front of the word pair at 0x3FFF8. All files for this model that are at hand either begin at 0x40000 (FWN 0.03b..0.07b) and
   leave both alone, or they contain the whole boot area (Night, bronze, flash_boot_A6) and replace both: the pair can never name a place that somebody else has overwritten.
   Above 0x317000 that would not be so: there FWN keeps its voice recordings (its 0808c1fc, 0808cad0), where Night begins at 0x357000. */
#define KEEP_AT     0x882f0000u        /* 16 sectors: the state of Aleonic, an append-only log (mod/keep.c).
                                         Below 0x300000, so that the upper megabyte can stay locked while it is written */
#define SLOT_A      0x88300000u        /* two places of 128 KB for the module: an update always goes into the one not in use */
#define SLOT_B      0x88320000u
#define SLOT_SIZE   0x20000u
#define RESIDENT_AT 0x8803f000u        /* zeros before, read by nobody. Written once, with one erase; the pair stays blank until the trial start was good */
#define RESIDENT_SUM 0xff4u            /* sum over all words before it; behind it only the pair */
#define SLOT_IMAGE  0x1000u            /* the unpacked module; the head has the slot's first sector for itself */
#define SLOT_MAGIC  0x53484c32u        /* "SHL2" */
#define SLOT_GOOD   0x600dc0deu        /* programmed last and alone, after everything else was read back; 0 = given up */
typedef struct { unsigned magic,seq,seq_inv,size,load,version,from,end,night,crc,good; } Head;
/* load: where the module runs; it may move or grow later without a new resident part. from, end, night: sampled sum of the old firmware this module was made for.
   crc: over the nine words before it and the module. The module's own header stays as it is: magic, sysinit, image bytes, end of bss, early entry (0 = go on) */
#define LOAD_LOW    0x82200000u        /* no module below this: Night's heap needs its room */
#define LOAD_END    0x823ff000u        /* nor above this: the copy of the second stage. Where the module's window ends and its flash shadow begins is the module's own affair, it may change with every version */
#define EV_START    0x5d000100u        /* what the resident part has decided, see the W_ values */
enum { W_SLOT_A=1,W_SLOT_B=2,W_KEY=3,W_CRASH=4,W_NOTHING=5,W_SELF=6,W_OTHER=7,W_OFF=8,W_REFUSED=9,W_LINE=10 };
