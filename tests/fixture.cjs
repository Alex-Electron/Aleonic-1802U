const {rxCrc}=require('../web/calibration.js');
function fixture(cps){
  const data=Buffer.alloc(4194304,255);
  const u32=(p,v)=>data.writeUInt32LE(v,p);
  for(let i=0;i<(cps?223:18);i++){
    const a=0x3a0000+4096*Math.floor(i/7),d=a+68+16*(i%7),p=a+512*(1+i%7);
    u32(a,0xbabeface);u32(a+4,0xcafe0000);data.write('NVRAM',a+32);
    u32(d,0xff00+65536*(i?8+i:0));
    if(i===0){u32(p,0xaacc1122);u32(p+40,rxCrc(data.subarray(p,p+40)));}
    else{
      u32(p,8);u32(p+4,2);u32(p+8,i-1);
      data.fill(0,p+16,p+512);
      if(i===1){
        const q=p+16;
        u32(q,0x54554e46);u32(q+4,2+500*65536);
        data.writeUInt16LE(0xf9a5,q+98);data.writeInt16LE(50,q+72);
        data.writeInt16LE(4,q+93);data.writeInt16LE(-3,q+95);
        u32(q+328,0x54554e47);u32(q+332,0x54554e48);
      }
      if(i>=18){
        u32(p+4,3);u32(p+8,i-18);
        data.set(cps.subarray((i-18)*496,(i-17)*496),p+16);
      }
      u32(p+12,rxCrc(data.subarray(p+16,p+512)));
    }
    u32(d+12,rxCrc(data.subarray(p,p+512)));
  }
  u32(0x3ff008,0xabc456);
  data.fill(0,0x3ff00c,0x3ff060);
  return data;
}
module.exports=fixture;
