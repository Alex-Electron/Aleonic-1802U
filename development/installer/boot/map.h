/* Memory plan. Verified against the Night start-up copies (Research/radio-control-map.md, section 12). */
#define STUB_AT    0x81c08000u  /* SRAM: free until Night's vocoder overlay is copied late in start-up */
#define STAGE1_AT  0x81c08c00u  /* relocated copy of Night 88040010..880404f8 */
#define IMAGE_AT   0x81c09400u  /* packed module image as loaded by the monitor, first part */
#define IMAGE_END  0x81c0ec00u  /* the ROM monitor uses memory from about 81c0eea0 on: seen on the radio on 22.12.2026 */
#define TAIL_AT    0x81c06000u  /* second part of the image; below it Night's start stack, above it the stack of stub and stage 1 (from 81c077e0 down) */
#define TAIL_END   0x81c07400u
#define LOW_AT     0x81c00800u  /* third part, only used when the image needs it: Night fills this area in its second stage, after our unpacking; stage 1 leaves it alone (emulated) */
#define LOW_END    0x81c05800u
#define CRC_AT     0x81c09100u  /* behind the stage 1 copy: checksums of flash sectors, stub command 3 */
#define CRC_FIRST  0x357000u    /* everything Night can write: recorder area, file system, crash record */
#define CRC_COUNT  169u
#define MODULE_AT  0x82350000u  /* PSRAM: the top 704 KB of Night's heap; 256 KB for the module (192 until 0.35G, at 82360000), the rest for the flash shadow. Until 0.22 the module lay at 82370000; of the heap that it left, 1.44 MB had never been used (radio, 23.12.2026). The tools find the module by the end of the heap (tools/lab.py) */
#define SHADOW_AT  0x82390000u  /* copy-on-write flash sectors: 96 fixed for 3A0000..3FFFFF, 15 for any others */
#define SHADOW_END 0x823ff000u
#define STAGE2_AT  0x823ff000u  /* relocated copy of Night 88040a00..88040db8 */
#define TRIED_AT   0x823ffffcu  /* the start part in the flash chip leaves TRIED here when it starts our module after an orderly restart, our task clears it (main.c). Behind the copy above, used by nobody */
#define TRIED      0x64726974u
#define PSRAM_END  0x82400000u
#define UNCACHED(a) ((a)|0x20000000u)
#define MODULE_MAGIC 0x53484430u /* "SHD0", first word of the unpacked image */
#define PACKED_MAGIC 0x53484431u /* "SHD1", see tools/pack.py */
#define PIECE_MAGIC 0x53484432u  /* "SHD2": one piece of an image that is too big to be loaded at once */
/* progress events on the host port; run.py names them */
#define EV_SYSINIT 0x5d000001u
#define EV_HOOKED  0x5d000010u  /* low bit: LCD loader pointer replaced */
#define EV_LCD     0x5d000002u
#define EV_TASK    0x5d000003u
#define EV_PIECES  0x5d000004u  /* the second stub (stub.c, PIECES) waits for commands: the PSRAM is on */
#define EV_BRIDGE  0xbad00000u  /* | relocated calls <<8 | shadow_install result; 0xbad0ffff: the unpacked image is damaged */
