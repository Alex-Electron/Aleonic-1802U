/* AM envelope demodulator + I/Q carrier AFC & coherence telemetry + PSRAM I/Q capture for Night's BCPU.
   Compiled for MIPS32 (-march=mips1 -Os -msoft-float -mno-abicalls -fno-pic -G0),
   loaded into reserved heap tail 0xA1E9E700..0xA1E9EEFF. Called via JALX from 0x81e85a84. */
#include <stdint.h>

typedef struct {
    uint32_t seq;       /* +0x00 */
    int32_t  acc_re;    /* +0x04 */
    int32_t  acc_im;    /* +0x08 */
    uint32_t acc_pwr;   /* +0x0c */
    uint32_t env_dc;    /* +0x10 */
    int16_t  hist[10];  /* +0x14..+0x27 */
    uint32_t gain_q8;   /* +0x28: 0 -> 256 (0 dB); 128=-6dB, 256=0dB, 512=+6dB, 1024=+12dB, 2048=+18dB */
    uint32_t iq_ctrl;   /* +0x2c: bit 0 = capture enable, bit 1 = ring mode (0=one-shot) */
    uint32_t iq_base;   /* +0x30: uncached PSRAM address (e.g. 0xa2200000 or 0xa2400000) */
    uint32_t iq_words;  /* +0x34: buffer size in 32-bit (I16,Q16) pairs */
    uint32_t iq_pos;    /* +0x38: current write index (0..iq_words) */
    int32_t  lp1;       /* +0x3c: 48 kHz 2-pole anti-alias LPF state 1 */
    int32_t  lp2;       /* +0x40: 48 kHz 2-pole anti-alias LPF state 2 */
} AmState;

#define AM_ST ((volatile AmState *)0xa1e9ee00u)

static uint32_t isqrt32(uint32_t x) {
    uint32_t r = 0, b = 1u << 30;
    while (b > x) b >>= 2;
    while (b) {
        if (x >= r + b) { x -= r + b; r = (r >> 1) + b; }
        else r >>= 1;
        b >>= 2;
    }
    return r;
}

__attribute__((section(".text.entry")))
void am_demod(const int16_t *iq, int16_t *out, int n) {
    volatile AmState *st = AM_ST;
    if (st->iq_ctrl & 1u) {
        const uint32_t *iqw = (const uint32_t *)iq;
        volatile uint32_t *dst = (volatile uint32_t *)st->iq_base;
        uint32_t pos = st->iq_pos, lim = st->iq_words, ring = st->iq_ctrl & 2u;
        if (dst && lim) {
            for (int k = 0; k < n; k++) {
                if (pos >= lim) {
                    if (!ring) { st->iq_ctrl &= ~1u; break; }
                    pos = 0;
                }
                dst[pos++] = iqw[k];
            }
            if (!ring && pos >= lim) st->iq_ctrl &= ~1u;
            st->iq_pos = pos;
        }
    }
    int32_t sum_re = 0, sum_im = 0;
    uint32_t sum_pwr = 0;
    uint32_t dc0 = st->env_dc >> 8;
    if (dc0 < 64u) dc0 = 64u;
    uint32_t g = st->gain_q8;
    if (!g) g = 256u;
    uint32_t scale_q8 = (g << 12) / dc0;
    uint32_t seq = st->seq;
    int32_t lp1 = st->lp1, lp2 = st->lp2;
    for (int k = 0; k < n; k++) {
        int32_t i = iq[2 * k];
        int32_t q = iq[2 * k + 1];
        uint32_t p = (uint32_t)(i * i + q * q);
        int32_t env = (int32_t)isqrt32(p);
        if (!seq && !k) st->env_dc = (uint32_t)env << 8;
        st->env_dc += (uint32_t)(((int32_t)((uint32_t)env << 8) - (int32_t)st->env_dc) >> 12);
        int32_t s = ((env - (int32_t)(st->env_dc >> 8)) * (int32_t)scale_q8) >> 8;
        if (s > 20000) s = 20000;
        else if (s < -20000) s = -20000;
        int32_t d1 = s - lp1; lp1 += (d1 + (d1 << 1)) >> 3;
        int32_t d2 = lp1 - lp2; lp2 += (d2 + (d2 << 1)) >> 3;
        int32_t y = lp2;
        if (y > 16000) y = 16000;
        else if (y < -16000) y = -16000;
        out[k] = (int16_t)y;
        int32_t pi = (k < 5) ? st->hist[2 * k]     : iq[2 * (k - 5)];
        int32_t pq = (k < 5) ? st->hist[2 * k + 1] : iq[2 * (k - 5) + 1];
        sum_re += (i * pi + q * pq) >> 8;
        sum_im += (pi * q - pq * i) >> 8;
        sum_pwr += p >> 8;
    }
    st->lp1 = lp1;
    st->lp2 = lp2;
    if (n >= 5) {
        for (int j = 0; j < 10; j++) st->hist[j] = iq[2 * (n - 5) + j];
    }
    st->acc_re += (sum_re - st->acc_re) >> 3;
    st->acc_im += (sum_im - st->acc_im) >> 3;
    st->acc_pwr += (uint32_t)(((int32_t)sum_pwr - (int32_t)st->acc_pwr) >> 3);
    st->seq = seq + 1u;
}
