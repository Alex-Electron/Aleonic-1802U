/* One request per slot. Never change power/pin permissions. Only stored
 * simplex FM. Require a live, idle receiver and a matching channel record. */
extern int css_idle(u32);
static FAR int arts_permitted(u32 record,u32 hz,u32 tone){
    return tx_pin && tx_strong && !tx_on && !tx_text && !relay && !self_for &&
        !tx_bench && !tx_trial && !probe_active && !tx_tone && !mic_state &&
        !rec_tx_arm && !rec_tx_active && !rec_parrot_tx && !rec_mic &&
        !replay_left && !rec_play_spk && !rec_manual && rec_auto!=3 && !rf_am &&
        !live[L_FAULT] && tx_zero_ok && core_state==CORE_RX &&
        !tx_key() && !(GPIO_IN&TX_PINS) && hz==rf_hz && css_idle(record) &&
        (tone>>14==2 || tone>>14==3) && (tone&0x3fff) &&
        second>=15000 && second<=22000;
}
FAR int arts_start(u32 record,u32 hz,u32 tone,u32 power){
    if(arts_tx || !arts_permitted(record,hz,tone) ||
       !tune_power(hz,power,&tx_ramp,&tx_amp) || !arts_permitted(record,hz,tone))return 0;
    tx_sub=tone&0x3fff;
    tx_sub_kind=tone>>14==3?0x81:1;
    arts_limit=second/2;
    arts_stop=0;
    arts_tx=1;
    if(!tx_open(hz) || !tx_on || core_state!=CORE_TX){if(tx_on)tx_kill(0xc07603);arts_tx=0;return 0;}
    tx_eaten=tx_seen[6];arts_piece=TICKS;
    return 1;
}
static FAR void arts_follow(void){
    if(!tx_on || core_state!=CORE_TX){arts_tx=0;return;}
    u32 t=TICKS;tx_alive=t;
    if(tx_eaten!=tx_seen[6]){tx_eaten=tx_seen[6];arts_piece=t;}
    if(t-arts_piece>1850){tx_kill(0xc07602);arts_tx=0;return;}
    if(arts_stop || !(GPIO_IN&2) || t-tx_since>=arts_limit || live[L_FAULT]){
        u32 back=tx_back;
        tx_close(TX_TIME);
        arts_tx=0;
        if(!live[L_FAULT])core_listen(back);
    }
}
