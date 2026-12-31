'use strict';
// Direct browser transport. There is only one in-flight request on a port.
const Radio = (() => {
  const wait=ms=>new Promise(resolve=>setTimeout(resolve,ms));
  const check=(ok,code)=>{if(!ok) throw Error(code);};
  const equal=(a,b)=>a.length===b.length && a.every((v,i)=>v===b[i]);
  const xor=a=>a.reduce((n,x)=>n^x,0);
  const bytes=(...args)=>Uint8Array.of(...args);
  const le=x=>[x,x>>>8,x>>>16,x>>>24].map(v=>v&255);
  const word=(b,i=0)=>(b[i]|b[i+1]<<8|b[i+2]<<16|b[i+3]<<24)>>>0;
  const crc=b=>(rxCrc(b,0xffffffff)^0xffffffff)>>>0;
  const digest=async b=>Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256',b)),
    n=>n.toString(16).padStart(2,'0')).join('');

  class Link {
    constructor(port){this.port=port;this.received=0;this.cancelled=false;}
    cancel(){
      this.cancelled=true;
      this.reader?.cancel().catch(()=>{});
    }
    async open(baudRate){
      if(this.opened)await this.close();
      await this.port.open({baudRate,bufferSize:262144,dataBits:8,stopBits:1,parity:'none',flowControl:'none'});
      this.opened=true;
      try{
        await this.port.setSignals({dataTerminalReady:false,requestToSend:false});
        this.reader=this.port.readable.getReader();
        this.writer=this.port.writable.getWriter();
      }catch(e){await this.close();throw e;}
    }
    async close(){
      if(!this.opened)return;
      try{
        if(this.reader)await this.reader.cancel();
      }finally{
        this.reader?.releaseLock();this.writer?.releaseLock();
        this.reader=this.writer=null;
        this.opened=false;
        await this.port.close();
      }
    }
    async write(data){await this.writer.write(data);}
    async chunk(deadline){
      const ms=deadline-performance.now();
      check(ms>0,'timeout');
      let timer;
      try{
        const {value,done}=await Promise.race([this.reader.read(),
          new Promise((_,reject)=>{timer=setTimeout(()=>reject(Error('timeout')),ms);})]);
        check(!this.cancelled,'cancelled');
        check(!done && value,'unplugged');
        this.received+=value.length;
        return value;
      }finally{clearTimeout(timer);}
    }
  }

  const HEAD=772, SIZE=101224, TOTAL=HEAD+SIZE;
  function command(id,payload=[]){
    const body=bytes(6+payload.length,id>>>8,id,...payload);
    return bytes(0xaa,...body,xor(body),0xbb);
  }
  function checksum(b){
    let x=0;
    for(let i=0;i<b.length;i+=2)x^=b[i]|b[i+1]<<8;
    return x;
  }
  async function response(link,id,ms=3500){
    const end=performance.now()+ms;
    let data=[];
    while(true){
      for(const x of await link.chunk(end)){
        data.push(x);
        while(data.length && (data[0]!==170 || (data.length>1&&(data[1]<6||data[1]>206))))data.shift();
        if(data.length===data[1]){
          check(data.at(-1)===187 && !xor(data.slice(1,-1)) &&
            (data[2]<<8|data[3])===(id|0x8000),'badReply');
          return Uint8Array.from(data.slice(4,-2));
        }
      }
    }
  }
  function validCps(b){
    const text=(p,n)=>String.fromCharCode(...b.subarray(p,p+n));
    const u16=i=>b[HEAD+i]|b[HEAD+i+1]<<8;
    check(b.length===TOTAL && text(0,8)==='AUCTUSA6' && text(HEAD+24,6)==='BF1802' &&
      text(HEAD+96,6)==='230MHz' && u16(248)>0 && u16(248)<=32 &&
      u16(0x7348)>0 && u16(0x7348)<=1024,'wrongRadio');
  }
  const speeds=[9600,115200,38400,57600,19200,230400,460800,921600,4800,2400,1200];
  function baud(value){
    const text=String(value).trim();
    if(!text)return null;
    check(/^\d+$/.test(text)&&Number(text)>0&&Number(text)<=0xffffffff,'badRate');
    return Number(text);
  }
  async function readCps(link,progress,pause=wait,options={}){
    // Probe only with a read request. Never retry a write, or switch rates
    // once the radio has acknowledged the transfer.
    const rates=options.auto?speeds:[baud(options.rate??9600)];
    let header,opened=false,lastError;
    for(const rate of rates){
      check(rate,'badRate');
      options.probe?.(rate);
      try{await link.open(rate);}
      catch(e){
        if(!options.auto||e.name!=='NetworkError')throw e;
        lastError=e;continue;
      }
      opened=true;
      await pause(250);
      await link.write(command(0x100,[0,1,194,0]));
      try{header=await response(link,0x100,options.auto?(rate===9600?1800:950):3500);}
      catch(e){
        if(!options.auto||e.message!=='timeout')throw e;
        await link.close();continue;
      }
      check(header.length===15 && header[0]===1 &&
        new DataView(header.buffer).getUint32(1)===TOTAL,'wrongRadio');
      options.found?.(rate);
      break;
    }
    if(!opened)throw lastError;
    check(header,'noCps');
    await pause(600);await link.open(115200);await pause(200);
    await link.write(command(0x101));
    const b=new Uint8Array(TOTAL), end=performance.now()+25000;
    let pos=0;
    while(pos<TOTAL){
      const part=await link.chunk(end);
      check(pos+part.length<=TOTAL,'badReply');
      b.set(part,pos);pos+=part.length;progress(pos,TOTAL);
    }
    check(checksum(b)===(header[13]|header[14]<<8),'crc');
    validCps(b);
    return b;
  }
  function edited(original,edits){
    validCps(original);
    const out=original.slice(), view=new DataView(out.buffer);
    for(const {index,name,hz} of edits){
      const p=HEAD+0x734c+44*index;
      check(Number.isInteger(index)&&index>=0&&index<1024&&[1,3].includes(out[p+2]),'invalid');
      if(name!==undefined){
        check(typeof name==='string' && name.trim() && /^[ -~]{1,16}$/.test(name),'names');
        const q=HEAD+0x1234c+20*index;
        out.fill(0,q,q+16);out.set(new TextEncoder().encode(name),q);
      }
      if(hz!==undefined){
        // Only change RX inside the original band. Never mirror an edit into TX.
        const old=view.getUint32(p+4,true);
        check(Number.isInteger(hz) && hz%10===0 &&
          [[136000000,174000000],[400000000,480000000]].some(([lo,hi])=>
            old>=lo&&old<=hi&&hz>=lo&&hz<=hi),'badHz');
        view.setUint32(p+4,hz,true);
      }
    }
    check(!equal(original,out),'noChanges');
    return out;
  }
  async function writeCps(link,original,edits,report,pause=wait){
    const next=edited(original,edits);
    const fresh=await readCps(link,(n,m)=>report('recheck',n,m),pause);
    check(equal(fresh,original),'changed');
    const blob=next.subarray(HEAD),sum=checksum(blob);
    await link.open(9600);await pause(250);
    report('writing',0,SIZE);
    await link.write(command(0x102,[0,1,...le(SIZE).reverse(),sum,sum>>>8,0,0,150,0]));
    check(equal(await response(link,0x102),bytes(1,0)),'refused');
    await pause(600);await link.open(38400);await pause(200);
    for(let i=0;i<SIZE;i+=256){
      const chunk=blob.subarray(i,i+256);
      await link.write(chunk);
      report('writing',i+chunk.length,SIZE);
      if(i+chunk.length<SIZE)await pause(Math.ceil(chunk.length*10000/38400)+25);
    }
    check(equal(await response(link,0x103,9000),bytes(1,0,0)),'unconfirmed');
    report('reboot',0,1);await link.close();await pause(18000);
    const actual=await readCps(link,(n,m)=>report('verify',n,m),pause);
    check(equal(actual.subarray(HEAD),blob),'unconfirmed');
    return actual;
  }

  // The host monitor uses escaped byte frames and interleaved reply/event traffic.
  function frame(op,address,payload=[]){
    const b=bytes(255,op,...le(address),...payload);
    const out=[173,0,b.length];
    for(const v of [...b,xor(b)]){
      if(v===92||v===17||v===19)out.push(92,v^255);
      else out.push(v);
    }
    return Uint8Array.from(out);
  }
  const RESET=0xa1a000a0,CTX=0xa1c000a0,SRAM=0xa1c08000;
  const windows=[[CTX,CTX+20],[RESET,RESET+4],[SRAM,0xa1c0ec00],
    [0xa1c06000,0xa1c07400],[0xa1c00800,0xa1c05800]];
  class Monitor {
    constructor(link){
      this.link=link;this.seq=0;this.esc=false;this.buf=[];this.queue=[];this.pos=0;
    }
    feed(input){
      const b=this.buf;
      for(let x of input){
        if(this.esc){x^=255;this.esc=false;}
        else if(x===92){this.esc=true;continue;}
        b.push(x);
        while(b.length&&(b[0]!==173 || (b.length>1&&b[1]!==0) ||
          (b.length>2 && b[2]!==3 && b[2]!==6) || (b.length>3&&b[3]!==255)))b.shift();
        if(b.length!==b[2]+4)continue;
        check(!xor(b.slice(3)),'crc');
        this.queue.push([b[4],b[2]===3?b[5]:word(b,5)]);
        b.length=0;
      }
    }
    async take(deadline){
      while(this.pos===this.queue.length){
        this.pos=0;this.queue.length=0;
        this.feed(await this.link.chunk(deadline));
      }
      return this.queue[this.pos++];
    }
    async event(expected,ms){
      const end=performance.now()+ms;
      while(true){
        const [id,n]=await this.take(end);
        if(!id&&n===expected)return;
        if(!id&&this.armed&&[0xffffffff,0x55,4,0x55555666].includes(n))throw Error('restarted');
      }
    }
    async rd(a,reg=false){
      const id=this.seq=this.seq%240+1;
      await this.link.write(frame(reg?4:2,a,[id]));
      const end=performance.now()+450;
      while(true){
        const [key,v]=await this.take(end);
        if(!key && [0xffffffff,0x55,4,0x55555666].includes(v))throw Error('restarted');
        if(key===id)return v;
      }
    }
    reg(n,v){
      check((n===5&&[253,254,255].includes(v))||(n===0&&v===1)||(n===1&&v===8),'invalid');
      return this.link.write(frame(132,n,[v]));
    }
    async load(a,data){
      check(windows.some(([lo,hi])=>lo<=a&&a+data.length<=hi)&&data.length%4===0,'invalid');
      for(let i=0;i<data.length;i+=32){
        check(!this.armed || performance.now()-this.aliveAt<20000,'timeout');
        const part=data.slice(i,i+32);
        await this.link.write(frame(131,a+i,part));
        for(let j=0;j<part.length;j+=4)check(await this.rd(a+i+j)===word(part,j),'ramMismatch');
      }
    }
    async mode(value){
      await this.link.write(frame(131,RESET,le(value)));
      check(((await this.rd(RESET))&0xfff0000)===value,'ramMismatch');
    }
    // Running 0.18.7, HOST only. These are digests of four 96-byte
    // identification windows. This path issues only word reads.
    async liveChannels(progress){
      const windows=[
        [0xa21806e0,'a4f820e1c025989e473a51b21b0f5b0e07fe134a13fa35e44a74ced927d33cc1'],
        [0xa2176a28,'af6ff644afe440ec8af16ddf8a737c3769f338beaca15290276797b475d8ae73'],
        [0xa2176974,'1d66dd798df2b97e2de117cc0e7cbaa4196d393b8c9f34bccb6aa7000f353b88'],
        [0xa2155204,'e4d851df718f8289de10e8f47de3bee0dddec0a5f9f8765fec94840b46fbb933']
      ];
      const block=async(address,length,offset)=>{
        const bytes=new Uint8Array(length),v=new DataView(bytes.buffer);
        for(let i=0;i<length;i+=4){
          check(!this.link.cancelled,'cancelled');
          v.setUint32(i,await this.rd(address+i),true);
          if(offset!==undefined&&i%256===0)progress(offset+i,2*SIZE);
        }
        return bytes;
      };
      for(const [address,expected] of windows)
        check(await digest(await block(address,96))===expected,'unknownBuild');
      const idle=async()=>check((await this.rd(0xa219d24c)&255)===0&&
        (await this.rd(0xa1c018d0)&255)===0,'notHome');
      await idle();
      const raw=await block(0xa2027824,SIZE,0);
      await idle();
      check(equal(raw,await block(0xa2027824,SIZE,SIZE)),'changed');
      await idle();
      const wrapped=new Uint8Array(TOTAL);
      wrapped.set(new TextEncoder().encode('AUCTUSA6'));wrapped.set(raw,HEAD);
      validCps(wrapped);
      progress(2*SIZE,2*SIZE);
      return raw;
    }
    async enter(ready,rate=921600,started=()=>{}){
      await this.link.open(rate);ready();
      try{await this.event(0xffffffff,45000);}
      catch(e){
        if(e.message!=='timeout')throw e;
        throw Error(this.link.received?'noMarker':'noBytes');
      }
      check(!this.link.cancelled,'cancelled');
      started();
      const start=performance.now();
      check(await this.rd(3,true)===128,'wrongRadio');
      for(const [a,n] of [[0x88000000,0xd9ef0045],[0x880754e8,0x37377473],
        [0x880f7fb0,0xd00668a0],[0x8809ea8c,0x740163fb]])
        check(await this.rd(a)===n,'wrongRadio');
      const r=await this.rd(RESET);
      check(r===await this.rd(RESET)&&!(r&~0xfff1111)&&!(r&0x20000),'wrongRadio');
      const fresh=()=>check(performance.now()-start<120&&this.pos===this.queue.length,'bootWindow');
      fresh();
      const old=r&0xfff0000;
      try{
        await this.mode(old|0xa0000);fresh();
        await this.reg(0,1);await wait(120);await this.reg(1,8);await this.reg(5,253);
        await this.event(0xff000001,3000);
      }finally{await this.mode(old);}
      this.armed=true;this.aliveAt=performance.now();
      check(!((await this.rd(0xa1a02008))&8)&&!((await this.rd(RESET))&1),'wrongRadio');
      const flags=await this.rd(0xa1c000cc),resume=await this.rd(0xa1c00274),xfer=await this.rd(0xa1c00278);
      const ram=a=>[0x81c0,0xa1c0].includes(a>>>16);
      check(!(ram(resume)&&await this.rd(resume)===0xb0075ec6)&&
        !((flags&64)&&ram(xfer)&&await this.rd(xfer)===0x4e6a821c),'wrongRadio');
    }
    async alive(){
      await this.reg(5,253);await this.event(0xff000001,700);
      this.aliveAt=performance.now();
    }
    async leave(){
      await this.reg(5,254);await this.event(0xff000003,2000);
      this.armed=false;
    }
    async start(arg){
      const ctx=[255,SRAM,0xa1c077e0,arg,0].flatMap(le);
      await this.load(CTX,ctx);
      await this.reg(5,255);
    }
    async readFlash(start,count,progress){
      check(Number.isInteger(start)&&Number.isInteger(count)&&count>0&&start>=0&&start+count<=1024,'invalid');
      const code=Uint8Array.from(atob(readerCode),c=>c.charCodeAt(0));
      check(await digest(code)==='1df92103b7894f092f9dcd739c953c32fdf31d3da5d89fa50beb9d88c4b8b636','crc');
      await this.alive();await this.load(SRAM,code);
      const data=new Uint8Array(count*4096),v=new DataView(data.buffer);
      for(let at=start;at<start+count;at+=24){
        const n=Math.min(24,start+count-at);
        await this.alive();await this.start(at|(n<<12));
        const end=performance.now()+15000;
        const next=async()=>{const [key,x]=await this.take(end);check(!key,'badReply');return x;};
        let marker=await next();
        if(marker===0xff000004)marker=await next();
        for(let k=at;k<at+n;k++){
          check((k===at?marker:await next())===(0x5ec70000|k),'badReply');
          const off=(k-start)*4096;
          for(let j=0;j<4096;j+=4)v.setUint32(off+j,await next(),true);
          check(await next()===crc(data.subarray(off,off+4096)),'crc');
          progress(k-start+1,count);
        }
        check(await next()===0xff000005 && await this.rd(CTX+16)===0x53484406,'badReply');
      }
      return data;
    }
  }
  return {speeds,baud,Link,Monitor,frame,command,readCps,writeCps,edited,digest,equal,crc,check,wait,word,le};
})();
if(typeof module!=='undefined')module.exports=Radio;
