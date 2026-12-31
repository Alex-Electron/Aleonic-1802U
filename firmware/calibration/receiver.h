#ifndef ALEONIC_RECEIVER_H
#define ALEONIC_RECEIVER_H
#include <stdint.h>

/* All offsets in the input are byte offsets. No erase/program interface. */
typedef struct {
    uint32_t fingerprint;
    uint16_t trim;
    int16_t hz, rssi_db, lna_db;
    uint8_t bands;
    uint32_t image[21];
} FactoryRx;

typedef struct {
    int16_t hz, rssi_db;
} RxAdjustment;

int factory_rx(const volatile uint8_t *flash, uint32_t size, FactoryRx *out);
int load_adjustment(const FactoryRx *base, const uint8_t *record, uint32_t size,
                    RxAdjustment *out);
/* Pure calculation. RSSI is the reading after the factory compensation.
   Refuse a correction that would leave the active receive band. */
int corrected_rx(const FactoryRx *base, RxAdjustment correction,
                 uint32_t dial_hz, uint32_t low_hz, uint32_t high_hz,
                 int16_t measured_dbm, uint32_t *target_hz, int32_t *display_dbm);
#endif
