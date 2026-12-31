'use strict';
// Trusted releases are pinned in the reviewed workbench. No local image picker.
// A package contains only the project SRAM stub, paired rehearsal / write
// commands and the new contents of changed sectors. Never import a full dump.
const Installer=(()=>{
  const {check,digest,equal,crc,word,frame,wait}=Radio;
  const unpack=s=>Uint8Array.from(atob(s),x=>x.charCodeAt(0));
  const size=4096, limit=0x357000, entry=0xa1c08000;
  function writable(at){
    return Number.isInteger(at)&&at%size===0&&at>=0x3f000&&at<limit&&
      (at<0x2f0000||at>=0x300000);
  }
  async function select(backup,catalog){
    check(backup.length===0x400000,'invalid');
    const base=await digest(backup.subarray(0,0x2f0000));
    const slots=await digest(backup.subarray(0x300000,limit));
    const item=catalog.find(r=>r.base===base&&r.slots===slots);
    if(!item)return null;
    if(item.source)check(await digest(backup)===item.source,'changed');
    const raw=unpack(item.payload);
    check(await digest(raw)===item.sha256,'crc');
    const pkg=JSON.parse(new TextDecoder().decode(raw));
    check(pkg.model==='DR-1802U'&&/^\d+\.\d+\.\d+$/.test(pkg.version)&&
      pkg.version===item.version&&pkg.jobs.length>0&&pkg.jobs.length<=128,'invalid');
    if(item.unit)check(await digest(backup.subarray(0x3f8000))===item.unit,'wrongRadio');
    const stub=unpack(pkg.stub);
    check(stub.length>0&&stub.length<=3072&&stub.length%4===0,'invalid');
    const expected=backup.slice(), jobs=[];
    for(const job of pkg.jobs){
      const dry=unpack(job.dry),apply=unpack(job.apply);
      for(const blob of [dry,apply]){
        check(blob.length<=48128&&blob.length>=12&&blob.length%4===0&&word(blob)===0x53484431,'invalid');
      }
      check(!equal(dry,apply)&&job.changes.length>0&&job.changes.length<=40,'invalid');
      const changes=[];
      for(const [at,before,encoded] of job.changes){
        check(writable(at)&&!changes.some(c=>c.at===at),'protected');
        const prior=expected.slice(at,at+size), next=unpack(encoded);
        check(next.length===size && await digest(prior)===before && !equal(next,prior),'changed');
        expected.set(next,at);changes.push({at,prior,next});
      }
      const addresses=changes.map(c=>c.at);
      check(Math.max(...addresses)-Math.min(...addresses)<=39*size,'invalid');
      jobs.push({dry,apply,changes});
    }
    check(await digest(expected.subarray(0,0x2f0000))===pkg.target &&
      await digest(expected.subarray(0x300000,limit))===pkg.targetSlots,'crc');
    return {stub,jobs,expected,version:pkg.version};
  }
  async function call(m,arg,expected){
    await m.start(arg);
    await m.event(0xff000005,15000);
    check(await m.rd(0xa1c000b0)===expected,'ramMismatch');
  }
  async function setup(m,stub){
    await m.alive();await m.load(entry,stub);
    await call(m,0,0x53484401);
  }
  async function protectedArea(m,stub,backup){
    await setup(m,stub);await call(m,3,0x53484403);
    for(let i=0;i<169;i++){
      const p=limit+i*size;
      check(await m.rd(0xa1c09100+i*4)===crc(backup.subarray(p,p+size)),'protected');
    }
  }
  async function send(m,stub,image,expected){
    await setup(m,stub);
    const padded=new Uint8Array(Math.ceil(image.length/1024)*1024);
    padded.set(image);
    for(let offset=0;offset<padded.length;offset+=32){
      if(performance.now()-m.aliveAt>9000)await m.alive();
      const a=offset<22528?0xa1c09400+offset:
        offset<27648?0xa1c06000+offset-22528:0xa1c00800+offset-27648;
      await m.link.write(frame(131,a,padded.subarray(offset,offset+32)));
      await wait(2);
    }
    await wait(60);await call(m,4,0x53484404);
    for(let i=0;i<padded.length;i+=1024){
      check(await m.rd(0xa1c09100+i/256)===crc(padded.subarray(i,i+1024)),'ramMismatch');
    }
    await call(m,1,0x53484402);
    await m.start(2);
    const end=performance.now()+90000;
    let skip=false,seen=false;
    while(true){
      const [id,v]=await m.take(end);
      if(id)continue;
      if(skip){skip=false;continue;}
      if((v>>>16)!==0xf1a5)continue;
      const n=v&65535;
      if(n===1)seen=true;
      if(n>=4&&n<=8)skip=true;
      if(n>=16){check(seen&&n===expected,'unconfirmed');break;}
    }
    // Return to the monitor only after a positive result from the writer.
    const old=(await m.rd(0xa1a000a0))&0xff50000;
    m.armed=false;
    try{
      await m.mode(old|0xa0000);await m.reg(0,1);await wait(120);
      await m.reg(1,8);await m.reg(5,253);await m.event(0xff000001,3000);
    }finally{await m.mode(old);}
    m.armed=true;m.aliveAt=performance.now();
  }
  async function compare(m,changes,key){
    const from=Math.min(...changes.map(c=>c.at)),to=Math.max(...changes.map(c=>c.at));
    check(to-from<=39*size,'invalid');
    const actual=await m.readFlash(from/size,1+(to-from)/size,()=>{});
    for(const c of changes)check(equal(actual.subarray(c.at-from,c.at-from+size),c[key]),'unconfirmed');
  }
  async function install(m,backup,plan,progress,journal){
    const current=await m.readFlash(0,1024,(i,n)=>progress('recheck',i,n));
    check(equal(current,backup),'changed');
    await protectedArea(m,plan.stub,backup);
    for(let i=0;i<plan.jobs.length;i++){
      const job=plan.jobs[i];
      progress('rehearsal',i+1,plan.jobs.length);
      await send(m,plan.stub,job.dry,0x12);
      await compare(m,job.changes,'prior');
      journal('begin',i+1);
      progress('writing',i+1,plan.jobs.length);
      await send(m,plan.stub,job.apply,0x10);
      await compare(m,job.changes,'next');
      await protectedArea(m,plan.stub,backup);
      journal('verified',i+1);
    }
    const result=await m.readFlash(0,1024,(i,n)=>progress('verify',i,n));
    check(equal(result,plan.expected),'unconfirmed');
    journal('complete',plan.jobs.length);
  }
  return {select,install,writable};
})();
if(typeof module!=='undefined')module.exports=Installer;
