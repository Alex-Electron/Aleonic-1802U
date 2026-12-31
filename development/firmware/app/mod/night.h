/* The place where the screens of Aleonic met the old firmware. There is none here: the names are the same, what stands behind them is ours (bridge.c, nv.c, main.c).
   Channels, zones and contacts keep the layout and the place they had in the old firmware's memory: that is the layout of the settings in the flash chip and of the computer program */
#ifndef NIGHT_H
#define NIGHT_H
#include <stdint.h>
#include "../boot/map.h"
typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8;
#define MEM32(a) (*(volatile u32*)(a))
#define MEM16(a) (*(volatile u16*)(a))
#define MEM8(a)  (*(volatile u8*)(a))
#define FROM_CABLE 1u
#define CPS           0x82027824u
#define CPS_SIZE      0x18b68u
#define CHANNELS      1024u
#define CH_REC(n)     (CPS+0x734c+(n)*0x2c)
#define CH_NAME(n)    ((const char*)(CPS+0x1234cu+(n)*20))
#define ZONE_COUNT(z) MEM16(CPS+(z)*0x68+0x11e)
#define ZONE_CH(z,i)  MEM16(CPS+(z)*0x68+0x124+2*(i))
#define ZONE_MAX      32u
#ifndef TICKS
#define TICKS         MEM32(0xa1a02014)
#endif
enum { K_MENU=28,K_UP=12,K_DOWN=20,K_EXIT=36,K_STAR=34,K_HASH=37,K_TOP=3,K_P1=2,K_P2=5 };
void light_level(u32),light_off(void); int time_now(void),time_set(u32,u32); void power_down(void);
#include "../../sms.h"
extern SmsText sms_box[8]; extern volatile u32 sms_count;
#define n_bright      light_level
#define n_dark        light_off
extern u32 app_ctx[64];                                /* +70 channel, +86 battery, +8a light */
#define APP_CTX       ((u32)app_ctx)
#define MB            0xa1b00000u
#endif
