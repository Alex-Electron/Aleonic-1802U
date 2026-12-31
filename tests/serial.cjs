'use strict';
const assert=require('node:assert/strict');
global.rxCrc=require('../web/calibration.js').rxCrc;
global.readerCode=require('node:fs').readFileSync('web/reader.js','utf8').split("'")[1];
global.Radio=require('../web/serial.js');
const Installer=require('../web/install.js');
const {command,le,crc,digest}=Radio;
const h=772,p=h+0x734c;
const raw=new Uint8Array(101996),v=new DataView(raw.buffer);
for(const [at,s] of [[0,'AUCTUSA6'],[h+24,'BF1802'],[h+96,'230MHz'],[h+0x1234c,'LOCAL']])
  raw.set(Buffer.from(s),at);
raw[h+248]=raw[p-4]=1;raw[p+2]=3;
v.setUint32(p+4,433425000,true);v.setUint32(p+8,430500000,true);
const edit=[{index:0,hz:433500000,name:'TEST'}],noop=()=>{};
class CPS {
  constructor(){this.data=raw.slice();this.queue=[];this.used=0;}
  open(rate){this.rate=rate;}
  close(){}
  chunk(){assert(this.queue.length);return this.queue.shift();}
  write(b){
    if(this.rate===38400&&b.length!==10){
      assert(b.length<=256);
      this.data.set(b,h+this.used);this.used+=b.length;
      if(this.used===101224){
        if(this.corrupt)this.data[p+4]^=1;
        this.queue.push(command(0x8103,[1,0,0]));
      }
    }else if(this.rate===115200){
      assert.deepEqual(b,command(0x101));
      this.queue.push(this.data.slice(0,5),this.data.slice(5));
    }else if(b[3]===0){
      assert.deepEqual(b,command(0x100,[0,1,194,0]));
      let sum=this.bad?1:0;
      for(let i=0;i<this.data.length;i+=2)sum^=this.data[i]|this.data[i+1]<<8;
      const reply=command(0x8100,[1,0,1,142,108,...Array(8).fill(0),sum,sum>>>8]);
      this.queue.push(reply.slice(0,3),reply.slice(3));
    }else{
      assert.equal(b[3],2);assert(this.journal);
      this.queue.push(command(0x8102,[1,0]));
    }
  }
}
async function run(){
  assert.equal(Radio.baud(''),null);
  for(const x of ['0','9600.5','-1','4294967296'])assert.throws(()=>Radio.baud(x),/badRate/);
  const probe=new CPS(),attempts=[];
  probe.chunk=function(){if(!this.queue.length)throw Error('timeout');return this.queue.shift();};
  probe.write=function(b){
    if(b.length===6)return CPS.prototype.write.call(this,b);
    assert.deepEqual(b,command(0x100,[0,1,194,0]));
    attempts.push(this.rate);
    if(this.rate===this.wanted)CPS.prototype.write.call(this,b);
  };
  probe.wanted=38401;
  await Radio.readCps(probe,noop,noop,{rate:'38401'});
  probe.wanted=19200;
  await Radio.readCps(probe,noop,noop,{auto:true});
  assert.deepEqual(attempts,[38401,9600,115200,38400,57600,19200]);
  probe.wanted=0;
  await assert.rejects(Radio.readCps(probe,noop,noop,{auto:true}),/noCps/);
  const link=new CPS();
  const write=()=>Radio.writeCps(link,raw,edit,(stage,n)=>{
    if(stage==='writing'&&!n)link.journal=true;
  },noop);
  link.bad=true;await assert.rejects(write,/crc/);
  link.bad=false;link.data[9]=1;await assert.rejects(write,/changed/);
  assert(!link.journal);link.data[9]=0;
  const result=await write();
  assert.equal(new DataView(result.buffer).getUint32(p+4,true),433500000);
  assert.deepEqual(result.slice(p+8,p+12),raw.slice(p+8,p+12));
  assert.equal(Buffer.from(result.slice(h+0x1234c,h+0x12350)).toString(),'TEST');
  for(const hz of [145000000,433000001,999000000])
    assert.throws(()=>Radio.edited(raw,[{index:0,hz}]),/badHz/);
  link.data=raw.slice();link.used=0;link.corrupt=true;
  await assert.rejects(write,/unconfirmed/);
  const flash=new Uint8Array(require('./fixture.cjs')());
  flash.set([17,19,92,255],0);
  for(const received of [0,10]){
    const boot=new Radio.Monitor({open:noop,received,chunk(){throw Error('timeout');}});
    await assert.rejects(boot.enter(noop),received?/noMarker/:/noBytes/);
  }
  const unknown=new Radio.Monitor({});
  unknown.rd=()=>0;
  await assert.rejects(unknown.liveChannels(noop),/unknownBuild/);
  const m=new Radio.Monitor({});
  const packet=Radio.frame(0,0xff5c1311);
  for(const byte of packet)m.feed([byte]);
  assert.deepEqual(await m.take(0),[0,0xff5c1311]);
  packet[packet.length-1]^=1;
  assert.throws(()=>m.feed(packet),/crc/);
  m.alive=m.load=noop;m.rd=()=>0x53484406;
  function* stream(arg){
    const from=arg&4095;
    yield 0xff000004;
    for(let i=from;i<from+(arg>>>12);i++){
      yield 0x5ec70000+i;
      const s=flash.subarray(i*4096,(i+1)*4096);
      for(let j=0;j<4096;j+=4)yield Radio.word(s,j);
      yield m.bad?0:crc(s);
    }
    yield 0xff000005;
  }
  m.start=arg=>{m.words=stream(arg);};
  m.take=()=>[0,m.words.next().value];
  assert.deepEqual(await m.readFlash(0,1024,noop),flash);
  m.bad=true;await assert.rejects(m.readFlash(0,1,noop),/crc/);
  assert.equal(await Installer.select(flash,[]),null);
  for(const a of [0,0x2f0000,0x357000,0x3a0000,0x3f8000])assert(!Installer.writable(a));
  const encode=b=>Buffer.from(b).toString('base64');
  const hash=b=>digest(b.subarray(0,0x2f0000)),target=flash.slice();
  target[0x40000]^=1;
  const at=0x40000,sector=b=>b.subarray(at,at+4096);
  const base=await hash(flash),slots=await digest(flash.subarray(0x300000,0x357000));
  const job={dry:encode([...le(0x53484431),...le(0),...le(0)]),
    apply:encode([...le(0x53484431),...le(1),...le(0)]),
    changes:[[at,await digest(sector(flash)),encode(sector(target))]]};
  const item=async()=>{
    const raw=Buffer.from(JSON.stringify({version:'1.0.0',model:'DR-1802U',stub:'AAAAAA==',
      jobs:[job],target:await hash(target),targetSlots:slots}));
    return {base,slots,version:'1.0.0',payload:encode(raw),sha256:await digest(raw)};
  };
  const entry=await item(),plan=await Installer.select(flash,[entry]);
  assert.deepEqual(plan.expected,target);
  await assert.rejects(Installer.install({readFlash:()=>target},flash,plan,noop,noop),/changed/);
  await assert.rejects(Installer.select(flash,[{...entry,sha256:'bad'}]),/crc/);
  const bound={...entry,source:await digest(flash)};
  const foreign=flash.slice();foreign[0x3ff00c]^=1;
  await assert.rejects(Installer.select(foreign,[bound]),/changed/);
  const log=[];
  const monitor={
    data:flash, alive:noop,load:noop,reg:noop,mode:noop,event:noop,
    readFlash(first,n){return this.data.slice(first*4096,(first+n)*4096);},
    link:{write(b){if(Radio.word(b,5)===0xa1c09400)monitor.apply=b[13]===1;}},
    start(arg){
      this.arg=arg;
      if(arg===2){
        this.events=[0xf1a50001,this.apply?0xf1a50010:0xf1a50012];
        if(this.apply)this.data=target;
      }
    },
    take(){return [0,this.events.shift()];},
    rd(a){
      if(a===0xa1c000b0)return 0x53484400+[1,2,0,3,4][this.arg];
      if(a===0xa1a000a0)return 0;
      if(this.arg===4){
        const block=new Uint8Array(1024);
        block.set(Buffer.from(this.apply?job.apply:job.dry,'base64'));
        return crc(block);
      }
      const p=0x357000+(a-0xa1c09100)*1024;
      return this.fail?0:crc(this.data.subarray(p,p+4096));
    }
  };
  monitor.fail=true;
  await assert.rejects(Installer.install(monitor,flash,plan,noop,noop),/protected/);
  monitor.fail=false;
  await Installer.install(monitor,flash,plan,noop,stage=>log.push(stage));
  assert.deepEqual(log,['begin','verified','complete']);
  job.changes[0][0]=0x3a0000;
  await assert.rejects(Installer.select(flash,[await item()]),/protected/);
  console.log('PASS simulated CPS write/readback, 4 MiB reader, catalog and protected ranges');
}
run().catch(e=>{console.error(e.message.slice(0,300));process.exitCode=1;});
