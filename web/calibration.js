'use strict';
// Local-only reader. No reference to the input buffer escapes this function.
function rxCrc(bytes, c=0) {
  for (const x of bytes) {
    c ^= x;
    for(let i=0;i<8;i++) c=(c>>>1)^((c&1)?0xedb88320:0);
  }
  return c>>>0;
}
// Accept a full dump or only the final 96 sectors read by the ROM monitor.
function nvFile(buffer,id,size){
  const b=new Uint8Array(buffer),v=new DataView(buffer);
  const u16=i=>v.getUint16(i,true),u32=i=>v.getUint32(i,true);
  function check(ok){if(!ok)throw Error('invalid');}
  check(b.length===0x400000||b.length===0x60000);
  const seen=new Set(),parts=new Map(),count=Math.ceil(size/496);
  for(let a=b.length-0x60000;a<b.length-0x4000;a+=4096){
    if(u32(a)!==0xbabeface||u32(a+32)!==0x4152564e||b[a+36]!==77||
       ![0xcafe0000,0xcafeb000,0xca000000].includes(u32(a+4)))continue;
    for(let i=0;i<7;i++){
      const d=a+68+16*i,p=a+512*(1+i),n=u16(d+2);
      if(u16(d)!==0xff00||n>=448)continue;
      check(!seen.has(n)&&rxCrc(b.subarray(p,p+512))===u32(d+12));
      seen.add(n);
      if(!n)check(u32(p)===0xaacc1122&&rxCrc(b.subarray(p,p+40))===u32(p+40));
      if(n<9||u32(p)!==8||u32(p+4)!==id)continue;
      const k=u32(p+8);
      if(id===3&&k>=count)continue;
      check(k<count&&!parts.has(k)&&rxCrc(b.subarray(p+16,p+512))===u32(p+12));
      parts.set(k,p+16);
    }
  }
  check(seen.has(0)&&parts.size===count);
  const result=new Uint8Array(size);
  for(const [k,p] of parts)result.set(b.subarray(p,p+Math.min(496,size-496*k)),496*k);
  return result;
}
function tuningInfo(payload){
  const v=new DataView(payload.buffer,payload.byteOffset,payload.length);
  const u16=i=>v.getUint16(i,true),u32=i=>v.getUint32(i,true),s16=i=>v.getInt16(i,true);
  function check(ok){if(!ok)throw Error('invalid');}
  const bands=u16(4);
  check(payload.length===8280&&u32(0)===0x54554e46&&bands>0&&bands<=21&&u16(98)===0xf9a5&&
        u16(6)<=4095&&u32(8192)===0xabc456);
  for(let i=0;i<bands;i++)check(u32(328+4*i)===0x54554e47+i);
  const hz=s16(72),rssi=s16(93),lna=s16(95);
  check(Math.abs(hz)<=2500&&Math.abs(rssi)<=40&&Math.abs(lna)<=40);
  return Object.freeze({bands,trim:u16(6),hz,rssi,lna,tag:rxCrc(payload)});
}
function calibrationBackup(buffer){
  const out=new Uint8Array(8292),view=new DataView(out.buffer);
  out.set([65,67,65,76,1,0,0,0]); // ACAL v1
  out.set(nvFile(buffer,2,8192),8);
  out.set(new Uint8Array(buffer,buffer.byteLength-0xff8,88),8200);
  const base=tuningInfo(out.subarray(8,8288));
  view.setUint32(8288,rxCrc(out.subarray(0,8288)),true);
  return {base,bytes:out};
}
function openCalibration(buffer){
  const v=new DataView(buffer);
  if(v.byteLength!==8292||v.getUint32(0)!==0x4143414c||v.getUint32(4,true)!==1||
     v.getUint32(8288,true)!==rxCrc(new Uint8Array(buffer,0,8288)))throw Error('invalid');
  return {base:tuningInfo(new Uint8Array(buffer,8,8280)),bytes:new Uint8Array(buffer)};
}
function factoryRx(buffer){
  if(buffer.byteLength!==4194304)throw Error('invalid');
  return calibrationBackup(buffer).base;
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
if(typeof module!=='undefined')module.exports={nvFile,calibrationBackup,openCalibration,factoryRx,rxRecord,rxLoad,rxCrc};
