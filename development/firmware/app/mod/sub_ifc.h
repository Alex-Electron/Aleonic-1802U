#include "subaudio.h"
/* Single interrupt producer, single main-loop reader. Copy a snapshot
   before advancing the index. Never write the modem's subaudio buffer. */
static volatile u32 signs[8][2],posted,generation;
volatile u32 rx_sub[5]; /* decoded, frequency, produced, lost snapshots, epoch */
static void sub_post(void){
 volatile u16 *p=(volatile u16*)(MB+0x140);
 u32 a=0,b=0;
 for(unsigned i=0;i<30;i++){
  a|=(u32)(p[2*i]!=0)<<i;
  b|=(u32)(p[60+2*i]!=0)<<i;
 }
 unsigned j=posted&7;
 signs[j][0]=a; signs[j][1]=b;posted++;
}
static void sub_service(int valid,u32 hz){
 static SubDetector state;
 static u32 taken,epoch;
 u32 gen=generation,end=posted;
 if(!valid && !rx_sub[1] && epoch==gen && taken==end)return;
 if(!valid || epoch!=gen || rx_sub[1]!=hz || end-taken>8){
  if(end-taken>8 && valid && epoch==gen)rx_sub[3]+=end-taken;
  taken=end;epoch=gen;state=(SubDetector){0};
  rx_sub[0]=0;rx_sub[1]=valid?hz:0;rx_sub[4]=gen;
 }
 while(taken!=end){
  u32 j=taken&7,a=signs[j][0],b=signs[j][1];
  if(posted-taken>8 || generation!=epoch)break;
  taken++;
  for(unsigned i=0;i<30;i++)sub_sample(&state,(a>>i)&1);
  for(unsigned i=0;i<30;i++)sub_sample(&state,(b>>i)&1);
 }
 rx_sub[2]=posted;
 rx_sub[0]=state.data.digital?state.data.digital:state.data.analog;
}
