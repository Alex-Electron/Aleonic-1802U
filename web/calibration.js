'use strict';
// Local-only reader. No reference to the input buffer escapes this function.
function rxCrc(bytes, c=0) {
  for (const x of bytes) {
    c ^= x;
    for(let i=0;i<8;i++) c=(c>>>1)^((c&1)?0xedb88320:0);
  }
  return c>>>0;
}
function factoryRx(buffer) {
  const b=new Uint8Array(buffer), v=new DataView(buffer);
  const u16=i=>v.getUint16(i,true), u32=i=>v.getUint32(i,true), s16=i=>v.getInt16(i,true);
  function check(ok){if(!ok)throw Error('Invalid factory calibration');}
  check(b.length===0x400000);
  const seen=new Set(),parts=new Map();
  for(let a=0x3a0000;a<0x3fc000;a+=4096){
    if(u32(a)!==0xbabeface || u32(a+32)!==0x4152564e || b[a+36]!==77 ||
       ![0xcafe0000,0xcafeb000,0xca000000].includes(u32(a+4)))continue;
    for(let i=0;i<7;i++){
      const d=a+68+16*i,p=a+512*(1+i),n=u16(d+2);
      if(u16(d)!==0xff00||n>=448)continue;
      check(!seen.has(n)&&rxCrc(b.subarray(p,p+512))===u32(d+12));
      seen.add(n);
      if(!n)check(u32(p)===0xaacc1122&&rxCrc(b.subarray(p,p+40))===u32(p+40));
      if(n<9||u32(p)!==8||u32(p+4)!==2)continue;
      const k=u32(p+8);
      check(k<17&&!parts.has(k)&&rxCrc(b.subarray(p+16,p+512))===u32(p+12));
      parts.set(k,p+16);
    }
  }
  check(seen.has(0)&&parts.size===17);
  let tag=0;
  for(let i=0;i<17;i++)tag=rxCrc(b.subarray(parts.get(i),parts.get(i)+(i===16?256:496)),tag);
  const p=parts.get(0), bands=u16(p+4);
  check(u32(p)===0x54554e46&&bands>0&&bands<=21&&u16(p+98)===0xf9a5&&
        u16(p+6)<=4095&&u32(0x3ff008)===0xabc456);
  for(let i=0;i<bands;i++)check(u32(p+328+4*i)===0x54554e47+i);
  const hz=s16(p+72),rssi=s16(p+93),lna=s16(p+95);
  check(Math.abs(hz)<=2500&&Math.abs(rssi)<=40&&Math.abs(lna)<=40);
  return Object.freeze({bands,trim:u16(p+6),hz,rssi,lna,
    tag:rxCrc(b.subarray(0x3ff008,0x3ff060),tag)});
}
function rxRecord(base,hz,db){
  if(!base||!Number.isInteger(hz)||!Number.isInteger(db)||Math.abs(hz)>2500||
      Math.abs(base.hz+hz)>2500||Math.abs(db)>20)throw RangeError('RX');
  const bytes=new Uint8Array(16),v=new DataView(bytes.buffer);
  v.setUint32(0,0x31585241,true);
  v.setUint32(4,base.tag,true);
  v.setInt16(8,hz,true);
  v.setInt16(10,db,true);
  v.setUint32(12,rxCrc(bytes.subarray(0,12)),true);
  return bytes;
}
function rxLoad(base,buffer){
  if(buffer.byteLength!==16)throw Error('size');
  const v=new DataView(buffer),hz=v.getInt16(8,true),db=v.getInt16(10,true);
  if(!rxRecord(base,hz,db).every((x,i)=>v.getUint8(i)===x))throw Error('profile');
  return {hz,db};
}
if(typeof module!=='undefined')module.exports={factoryRx,rxRecord,rxLoad,rxCrc};
