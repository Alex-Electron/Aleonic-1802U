#include "arts.h"
struct arts_event arts_step(struct arts_state *s, struct arts_config c, struct arts_input in, uint32_t now)
{
    struct arts_event event={SILENT,false};
    const bool rx=c.mode==ARTS_RX || c.mode==ARTS_TRX;
    const bool tx=c.mode==ARTS_TX || c.mode==ARTS_TRX;
    if ((!rx && !tx) || !in.analog_dcs || in.scanning ||
        (rx && (!c.timeout_ms || c.timeout_ms>INT32_MAX)) ||
        (tx && c.period_s!=25 && c.period_s!=55)) {
        *s=(struct arts_state){0};
        return event;
    }
    if (!s->active || s->config.channel_key!=c.channel_key || s->config.mode!=c.mode ||
        s->config.timeout_ms!=c.timeout_ms) {
        s->last_rx=s->last_loss_alert=0;
        s->last_slot=now;
        s->active=true;
        s->heard=s->lost=s->receiving=s->long_outage=false;
    }
    if(s->config.period_s!=c.period_s)s->last_slot=now;
    s->config=c;
    if (rx) {
        if (in.matching_dcs && !in.ptt) {
            if (!s->heard || s->lost) event.alert=CONTACT;
            else if (!s->receiving && c.periodic_beep) event.alert=ROUTINE;
            s->last_rx=now;
            s->receiving=s->heard=true;
            s->lost=s->long_outage=false;
        } else {
            s->receiving=false;
            if(s->lost && now-s->last_loss_alert>=360000000u)s->long_outage=true;
            // VX-351 profile: one loss alert until the next matching reception.
            const uint32_t since = s->last_rx;
            if (s->heard && !s->lost && !in.ptt && now-since >= c.timeout_ms) {
                s->lost=true;
                s->last_loss_alert=now;
                event.alert=LOST;
            }
        }
    }
    if (tx && now-s->last_slot >= 1000u*c.period_s) {
        s->last_slot=now; // skip blocked slots, no burst after a pause
        event.beacon_due=in.tx_permitted && !in.busy && !in.ptt && !in.matching_dcs && event.alert==SILENT;
    }
    return event;
}
