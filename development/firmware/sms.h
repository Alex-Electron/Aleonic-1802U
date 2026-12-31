/* Text messages of DMR, reception only: header and blocks of a data packet (ETSI TS 102 361-1 chapter 8, -3 chapters 5 to 7) -> text. No radio address in here: smstest/check.py on the computer */
#ifndef SMS_H
#define SMS_H
#include <stdint.h>
enum { SMS_TEXT=160, SMS_ROOM=63*24 };
typedef struct { uint32_t from,to; uint8_t group,whole,slot; uint16_t length; uint16_t text[SMS_TEXT]; } SmsText;      /* whole: checksum of the packet is right; text: UTF-16 */
typedef struct {
    uint8_t blocks,got,each,type,format,sap,kind,again; uint16_t pad; uint32_t from,to; uint8_t group,confirmed,waits;
    uint32_t have[2]; uint8_t data[SMS_ROOM];
} Sms;                                                                       /* one for each slot */
void sms_clear(Sms*);
int  sms_burst(Sms*,int type,const uint8_t *data,int bad,SmsText *out);    /* type: 6 header, 7 rate 1/2 (12 bytes), 8 rate 3/4 (25 bytes: 196 bits as sent, the last 4 in the low half), 10 rate 1 (24 bytes). 1: out holds a message, 2: a packet came that is no text */
int  sms_trellis(const uint8_t raw[25],uint8_t out[18]);                     /* rate 3/4: number of wrong bits on the best way through */
int  sms_plain(const uint16_t *t,int n,char *out,int room);                  /* one byte a letter as the fonts have them: Russian from 128 on */
#endif
