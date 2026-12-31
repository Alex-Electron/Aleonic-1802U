#include "receiver.h"

typedef const volatile uint8_t *Bytes;
static uint16_t u16(Bytes b) { return b[0] | ((uint16_t)b[1] << 8); }
static uint32_t u32(Bytes b) { return u16(b) | ((uint32_t)u16(b+2) << 16); }
static uint32_t checksum(uint32_t c, Bytes b, unsigned n) {
    while (n--) {
        c ^= *b++;
        for (int i=0; i<8; ++i) c=(c>>1)^((0u-(c&1u))&0xedb88320u);
    }
    return c;
}

/* Index only the tuning file. Ambiguous pages are never resolved by guessing. */
int factory_rx(Bytes flash, uint32_t size, FactoryRx *out) {
    if (!out) return 0;
    *out=(FactoryRx){0};
    if (!flash || size!=0x400000) return 0;
    uint32_t seen[14]={0};
    Bytes part[17]={0};
    for (unsigned a=0x3a0000; a<0x3fc000; a+=4096) {
        Bytes block=flash+a;
        uint32_t state=u32(block+4);
        if (u32(block)!=0xbabeface || u32(block+32)!=0x4152564e || block[36]!='M') continue;
        if (state!=0xcafe0000 && state!=0xcafeb000 && state!=0xca000000) continue;
        for (unsigned i=0; i<7; ++i) {
            Bytes d=block+68+16*i, p=block+512*(1+i);
            if (u16(d)!=0xff00) continue;
            unsigned n=u16(d+2);
            if (n>=448) continue;
            if (checksum(0,p,512)!=u32(d+12)) return 0;
            uint32_t bit=1u<<(n%32);
            if (seen[n/32]&bit) return 0;
            seen[n/32]|=bit;
            if (!n && (u32(p)!=0xaacc1122 || checksum(0,p,40)!=u32(p+40))) return 0;
            if (n<9 || u32(p)!=8 || u32(p+4)!=2) continue;
            unsigned k=u32(p+8);
            if (k>=17 || part[k] || checksum(0,p+16,496)!=u32(p+12)) return 0;
            part[k]=p+16;
        }
    }
    if (!(seen[0]&1)) return 0;
    uint32_t tag=0;
    for (unsigned i=0; i<17; ++i) {
        if (!part[i]) return 0;
        tag=checksum(tag,part[i],i==16?256:496);
    }
    Bytes t=part[0], mirror=flash+0x3ff008;
    unsigned count=u16(t+4);
    if (u32(t)!=0x54554e46 || !count || count>21 || u16(t+98)!=0xf9a5 ||
        u16(t+6)>4095 || u32(mirror)!=0x00abc456) return 0;
    for (unsigned i=0; i<count; ++i)
        if (u32(t+328+i*4)!=0x54554e47+i) return 0;
    int hz=(int16_t)u16(t+72), rssi=(int16_t)u16(t+93), lna=(int16_t)u16(t+95);
    if (hz < -2500 || hz>2500 || rssi < -40 || rssi>40 || lna < -40 || lna>40) return 0;
    out->fingerprint=checksum(tag,mirror,88);
    out->trim=u16(t+6);
    out->hz=hz;
    out->rssi_db=rssi;
    out->lna_db=lna;
    out->bands=(uint8_t)count;
    for (unsigned i=0; i<21; ++i) out->image[i]=u32(mirror+4+i*4);
    return 1;
}

/* ARX1 is an optional RX-only overlay. No valid record means zero change.
   The RSSI correction applies to displayed dBm after factory compensation. */
int load_adjustment(const FactoryRx *base, const uint8_t *p, uint32_t size,
                    RxAdjustment *out) {
    if (!out) return 0;
    *out=(RxAdjustment){0};
    if (!base || !base->bands || !p || size!=16 || u32(p)!=0x31585241 ||
        u32(p+4)!=base->fingerprint || checksum(0,p,12)!=u32(p+12)) return 0;
    int hz=(int16_t)u16(p+8), db=(int16_t)u16(p+10);
    if (hz < -2500 || hz>2500 || db < -20 || db>20 ||
        base->hz+hz < -2500 || base->hz+hz>2500) return 0;
    out->hz=(int16_t)hz;
    out->rssi_db=(int16_t)db;
    return 1;
}

int corrected_rx(const FactoryRx *base, RxAdjustment correction,
                 uint32_t dial_hz, uint32_t low_hz, uint32_t high_hz,
                 int16_t measured_dbm, uint32_t *target_hz, int32_t *display_dbm) {
    if (!base || !base->bands || !target_hz || !display_dbm ||
        dial_hz<low_hz || dial_hz>high_hz ||
        correction.hz < -2500 || correction.hz>2500 ||
        correction.rssi_db < -20 || correction.rssi_db>20) return 0;
    int offset=base->hz+correction.hz;
    if (offset < -2500 || offset>2500 ||
        (offset<0 && (unsigned)-offset>dial_hz-low_hz) ||
        (offset>0 && (unsigned)offset>high_hz-dial_hz)) return 0;
    *target_hz=dial_hz+(uint32_t)offset;
    *display_dbm=(int32_t)measured_dbm+correction.rssi_db;
    return 1;
}
