'use strict';
// Build the catalog only after the actual browser planner accepts the package.
const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path');
const {inflateSync}=require('node:zlib');
const {rxCrc,calibrationBackup}=require('../web/calibration.js');
if(!global.crypto)global.crypto=require('node:crypto').webcrypto;
global.rxCrc=rxCrc;
global.Radio=require('../web/serial.js');
const Installer=require('../web/install.js');
async function load(file,work){
  const read=name=>fs.readFileSync(path.join(work,name));
  const chip=Uint8Array.from(fs.readFileSync(file));
  const name='Aleonic-0.18.7.bin',bin=read(name);
  assert.equal(read('SHA256SUMS').toString(),await Radio.digest(bin)+'  '+name+'\n');
  assert.equal(bin.subarray(0,4).toString(),'AL18');
  const bytes=inflateSync(bin.subarray(36),{maxOutputLength:8*1024*1024});
  const sha256=await Radio.digest(bytes);
  assert.equal(sha256,bin.subarray(4,36).toString('hex'));
  const config=JSON.parse(bytes.toString());
  const source=await Radio.digest(chip);
  assert.equal(read('input.sha256').toString(),source);
  assert.equal(config.calibration,await Radio.digest(chip.subarray(0x3ff008,0x3ff060)));
  const entry={base:await Radio.digest(chip.subarray(0,0x2f0000)),
    slots:await Radio.digest(chip.subarray(0x300000,0x357000)),source,
    version:config.version,sha256,payload:bytes.toString('base64')};
  const plan=await Installer.select(chip,[entry]);
  assert(plan&&plan.jobs.length===config.jobs.length);
  assert.deepEqual(calibrationBackup(chip.buffer).bytes,calibrationBackup(plan.expected.buffer).bytes);
  for(const [a,b] of [[0,0x3f000],[0x40000,0x2b2000],[0x2f0000,0x320000],[0x357000,0x400000]])
    assert.deepEqual(chip.subarray(a,b),plan.expected.subarray(a,b));
  const web=path.join(work,'web');
  assert(!fs.existsSync(web));
  fs.cpSync(path.join(__dirname,'../web'),web,{recursive:true});
  fs.writeFileSync(path.join(web,'releases.js'),'const approvedReleases = Object.freeze(['+JSON.stringify(entry)+']);\n');
  const html=path.join(web,'index.html');
  fs.writeFileSync(html,fs.readFileSync(html,'utf8').replace('<main>',
    '<p role="alert"><strong>LAB 0.18.7 · Unreleased development build for one backup only. '+
    'Стендовая сборка для одной копии. Восстановление на рации не проверено.</strong></p><main>'));
  console.log('PASS browser plan, unchanged protected ranges and ACAL');
  return plan;
}
module.exports=load;
if(require.main===module)load(...process.argv.slice(2)).catch(e=>{console.error(e.message.slice(0,180));process.exitCode=1;});
