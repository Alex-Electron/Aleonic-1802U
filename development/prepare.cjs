'use strict';
// Run on the owner's machine. The input file is never copied into the tree.
const fs=require('node:fs'),path=require('node:path');
const {calibrationBackup}=require('../web/calibration.js');
const {createHash}=require('node:crypto');
const hash=b=>createHash('sha256').update(b).digest('hex');
function headers(flash,work){
  const {base,bytes}=calibrationBackup(Uint8Array.from(flash).buffer);
  const mirror=Buffer.from(bytes).readUInt32LE(8204+11*4); // legacy 433 MHz selection
  if((mirror>>>16)>4095||(mirror&65535)>255)throw Error('Invalid image rejection values');
  const target=path.resolve(work,'firmware');
  function output(name,lines){fs.writeFileSync(path.join(target,name),lines.join('\n')+'\n',{flag:'wx',mode:0o600});}
  const h=i=>flash.readUInt16LE(i),u=i=>flash.readUInt32LE(i);
  const list=(n,f)=>'{'+Array.from({length:n},(_,i)=>f(i)).join(',')+'}';
  const radio=[];
  for(const [name,start,end] of [['ana_first',0x10ad74,0x10ae40],['dig_first',0x10ae40,0x10ae7c],
    ['ana_second',0x10aea4,0x10aec0],['dig_second',0x10aec0,0x10af4c],['abb_radio',0x10ae7c,0x10aea4]])
    radio.push('static const u16 '+name+'[][2]='+list((end-start)/4,i=>list(2,j=>h(start+4*i+2*j)))+';');
  for(const [name,at] of [['fm_set',4],['dmr_set',2]])
    radio.push('static const u16 '+name+'[][2]='+list(24,i=>list(2,j=>h(0x10afd4+6*i+j*at)))+';');
  radio.push('static const u16 vco[8][5]='+list(8,i=>list(5,j=>h(0x10b090+10*i+2*j)))+';');
  for(const [name,at] of [['fir_a',0x2308c],['fir_b',0x230f2]])
    radio.push('static const u16 '+name+'[50]='+list(50,i=>h(0x45610+at-0x21260+2*i))+';');
  output('radio.h',[...radio,'#define MIRROR_BC '+(mirror>>>16),'#define MIRROR_BE '+(mirror&65535),
    '#define TRIM '+(base.trim<<4),'#define SCALE ('+(-1630-10*base.rssi)+')','#define CRYSTAL_HZ ('+base.hz+')']);
  const filters=[0x74,0x8c,0x94,0x9c,0x7c,0x84,0xa4,0xac,0xb4,0xbc].map(i=>0x131100+i);
  function sum(data){
    let x=0;
    for(let i=0;i<data.length;i+=4)x=((x<<5)|(x>>>27))^data.readUInt32LE(i);
    return '0x'+(x>>>0).toString(16)+'u';
  }
  const tap=0x1097c0,squelch=0x1311c4;
  output('core.h',['#define CORE_FLASH 0xa829d060u','#define CORE_WORDS 21100',
    '#define CORE_SUM '+sum(flash.subarray(0x29d060,0x29d060+84400)),
    '#define TAPS_FLASH 0xa81097c0u','#define TAPS_WORDS 533','#define SQUELCH_FLASH 0xa81311c4u',
    '#define SQUELCH_WORDS 32','#define TABLES_SUM '+sum(Buffer.concat([flash.subarray(tap,tap+2132),flash.subarray(squelch,squelch+128)])),
    'static const struct {u16 n,at;} filter_at[10]='+list(10,i=>'{'+u(filters[i])+','+(u(filters[i]+4)-0x88000000-tap)+'}')+';',
    '#define LEVEL_OFFSETS 0x'+(((base.rssi<<16)|(base.lna&65535))>>>0).toString(16)+'u']);
  output('tx/ramp.h',['static const u8 ramp_up[128]='+list(128,i=>h(0x479c0+2*i)>>>2)+';',
    '#define AMP_DATA '+list(43,i=>flash[0x10afa8+i])]);
}
module.exports=headers;
if(require.main===module){
  const [file,work]=process.argv.slice(2);
  if(!work||fs.statSync(file).size!==4194304)throw Error('Expected a 4 MiB backup and a private build directory');
  const flash=fs.readFileSync(file);
  const source=hash(Buffer.concat([flash.subarray(0,0x2f0000),flash.subarray(0x300000,0x357000)]));
  const initial='82ffd4a6a9c8eeb35a261c5c261ed79bb2c0195f8673ef5f98adf102f321976e';
  const update='53df2551c43535fcd5c3452345e9ac696fc75df4a6a92b9c760a3324e37941ba';
  if(source!==initial&&source!==update)throw Error('Unsupported base. Expected exact Night 1.2 or Aleonic B31 layout.');
  if(source===initial&&!flash.subarray(0x2f0000,0x300000).every(x=>x===255))throw Error('Profile area in use');
  headers(flash,work);
  fs.writeFileSync(path.join(work,'input.sha256'),hash(flash),{flag:'wx',mode:0o600});
}
