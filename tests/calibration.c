#include "receiver.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char dump[4194304], original[4194304], profile[16];
int main(void) {
    FactoryRx f;
    RxAdjustment d;
    assert(fread(dump,1,sizeof dump,stdin)==sizeof dump);
    memcpy(original,dump,sizeof dump);
    assert(factory_rx(dump,sizeof dump,&f));
    assert(fread(profile,1,16,stdin)==16);
    assert(load_adjustment(&f,profile,16,&d) && d.hz==125 && d.rssi_db==-2);
    uint32_t hz; int32_t dbm;
    assert(corrected_rx(&f,d,433425000,400000000,480000000,-98,&hz,&dbm));
    assert(hz==433425125u+f.hz && dbm==-100);
    assert(!corrected_rx(&f,d,480000000,400000000,480000000,-98,&hz,&dbm));
    assert(corrected_rx(&f,(RxAdjustment){0},433425000,400000000,480000000,-98,&hz,&dbm));
    assert(hz==433425000u+f.hz && dbm==-98);
    assert(!memcmp(original,dump,sizeof dump));
    f.fingerprint^=1;
    assert(!load_adjustment(&f,profile,16,&d) && !d.hz && !d.rssi_db);
    f.fingerprint^=1;
    for (unsigned i=0;i<128;i++) {
        profile[i/8]^=1u<<(i%8);
        assert(!load_adjustment(&f,profile,16,&d) && !d.hz && !d.rssi_db);
        profile[i/8]^=1u<<(i%8);
    }
    assert(!factory_rx(dump,sizeof dump-1,&f));
    dump[0x3ff008]^=1;
    assert(!factory_rx(dump,sizeof dump,&f));
    puts("PASS factory RX, immutable input, browser profile, foreign data and 128 bit flips");
}
