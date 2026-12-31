#ifndef SAT155_H
#define SAT155_H
#include <stdint.h>
typedef struct {
    uint32_t norad,aos,los,peak,profile,flags,hz,max_el;
    int32_t az,el,rate,delta;
} SatView; /* tenths of degrees, m/s, Hz */
typedef struct { uint32_t tuned,quiet_since,last; } SatRx;
/* Validate once before indexing immutable SAT1 data. Returns count, -1 on error. */
uint32_t sat_word(const uint8_t *); /* unaligned little-endian SAT1 field */
int sat_band(uint32_t hz);
int sat_validate(const uint8_t *,uint32_t);
const uint8_t *sat_record(const uint8_t *,uint32_t);
/* 0 before, 1 visible, 2 ended. Outside pass returns nearest endpoint. */
int sat_view(const uint8_t *,uint32_t,SatView *);
enum { SAT_HOLD, SAT_TUNE, SAT_RESTORE };
/* Commit tuned (0 after restore) and last only after successful action. */
int sat_action(SatRx *,uint32_t now_ms,uint32_t target_hz,int busy);
#endif
