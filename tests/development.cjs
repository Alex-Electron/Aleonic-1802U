'use strict';
// Exercise the compiler and linker with artificial register values.
// No accepted input fingerprint or install package is produced.
const fs=require('node:fs'),path=require('node:path');
const assert=require('node:assert/strict');
const {spawnSync}=require('node:child_process');
const headers=require('../development/prepare.cjs');
const work=process.argv[2];
const data=require('./fixture.cjs')();
for(let i=0;i<0x2b2000;i++)data[i]=(i*77+(i>>>8))&255;
for(let i=0;i<128;i++)data.writeUInt16LE(i*8,0x479c0+2*i);
for(let i=0;i<10;i++){
  data.writeUInt32LE(40,0x131174+8*i);
  data.writeUInt32LE(0x881097c0+i*80,0x131178+8*i);
}
const file=path.join(work,'test.bin');
fs.writeFileSync(file,data);
const rejected=spawnSync(process.execPath,[path.resolve(__dirname,'../development/prepare.cjs'),file,work]);
assert.notEqual(rejected.status,0);
assert.match(rejected.stderr.toString(),/Unsupported base/);
assert(!fs.existsSync(path.join(work,'input.sha256')));
headers(data,work);
assert(!fs.existsSync(path.join(work,'input.sha256')));
console.log('PASS unknown backup rejected, compiler fixture prepared');
