#include "../rf/synth.h"

/* The emulator maps just the settings region and SRAM. Never enable RF. */
static FactoryRx factory;
RxPlan result;
volatile uint32_t status;
void boot_probe(void) {
    if (status) { status=3; return; }
    if (!factory_rx((const volatile uint8_t *)0xa8000000u,0x400000,&factory)) {
        status=1;
        return;
    }
    status=plan_rx(&factory,(RxAdjustment){0},433425000,&result)?0x414c4f4b:2;
}
