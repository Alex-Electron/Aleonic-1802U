#ifndef DM1801_ARTS_H
#define DM1801_ARTS_H
#include <stdbool.h>
#include <stdint.h>
enum arts_mode { ARTS_OFF, ARTS_RX, ARTS_TX, ARTS_TRX };
enum arts_alert { SILENT, ROUTINE, CONTACT, LOST };
struct arts_config {
    uint32_t channel_key; // change on frequency, channel or CSS changes
    uint32_t timeout_ms;  // independent of the beacon interval
    uint8_t period_s;
    enum arts_mode mode;
    bool periodic_beep;
};
struct arts_state {
    struct arts_config config;
    uint32_t last_rx, last_slot, last_loss_alert;
    bool active, heard, lost, receiving, long_outage;
};
struct arts_input {
    bool analog_dcs, scanning, ptt, tx_permitted, busy;
    bool matching_dcs; // live qualified RX, never an unfiltered carrier
};
struct arts_event {
    enum arts_alert alert;
    bool beacon_due; // advisory only. Caller must recheck all TX guards.
};
struct arts_event arts_step(struct arts_state *,struct arts_config,struct arts_input,uint32_t);
#endif
