const {chromium}=require('playwright');
const assert=require('node:assert/strict');
const path=require('node:path');
(async()=>{
  const browser=await chromium.launch();
  try {
    const page=await browser.newPage({locale:'en-US',viewport:{width:1140,height:940}});
    const errors=[];
    page.on('pageerror',e=>errors.push(e.message));
    page.setDefaultTimeout(4000);
    await page.addInitScript(()=>{
      const serial=new EventTarget();
      serial.requestPort=async()=>window.fakePort;
      Object.defineProperty(navigator,'serial',{value:serial});
    });
    await page.goto('file://'+path.resolve('web/index.html'));
    assert(await page.isDisabled('#flash'));
    await page.click('#cps');
    const data=Buffer.alloc(101996),h=0x304;
    data.write('AUCTUSA6');data.write('BF1802',h+24);data.write('230MHz',h+96);
    data[h+0x734c+2]=3;data.writeUInt32LE(433425000,h+0x734c+4);data.write('LOCAL',h+0x1234c);
    const file=(name,buffer)=>({name,buffer,mimeType:'application/octet-stream'});
    await page.setInputFiles('#file',file('CPS.bin',data));
    await page.waitForSelector('tbody input:not(.rx)');
    assert.equal(await page.inputValue('tbody input:not(.rx)'),'LOCAL');
    assert(await page.isDisabled('#rename'));
    data[h+248]=data[h+0x7348]=1;
    await page.evaluate(bytes=>{
      const raw=Uint8Array.from(bytes);
      let sum=0;
      for(let i=0;i<raw.length;i+=2)sum^=raw[i]|raw[i+1]<<8;
      window.fakePort={
        async open(){
          let ctrl;
          this.readable=new ReadableStream({start(c){ctrl=c;}});
          this.writable=new WritableStream({write(b){
            if(b[3]===0)ctrl.enqueue(Radio.command(0x8100,[1,0,1,142,108,...Array(8).fill(0),sum,sum>>>8]));
            else if(b[3]===1)ctrl.enqueue(raw);
            else throw Error('unexpected write');
          }});
        },async setSignals(){},async close(){}
      };
    },[...data]);
    await page.click('#connect');
    assert.equal(await page.textContent('pre'),'Port selected');
    await page.click('#readMemory');
    await page.waitForSelector('#cancelWait');
    assert.match(await page.textContent('pre'),/READY.*921600.*0 bytes received/);
    await page.click('#cancelWait');
    await page.waitForFunction(()=>!document.querySelector('#read').disabled);
    assert.match(await page.textContent('pre'),/cancelled/);
    await page.check('#hold');await page.click('#readLive');
    await page.waitForSelector('#resume');await page.click('#cancelWait');
    await page.waitForFunction(()=>!document.querySelector('#read').disabled);
    await page.uncheck('#hold');
    await page.click('#read');
    await page.waitForSelector('#saveOriginal');
    await page.setInputFiles('#confirmCps',file('wrong.bin',Buffer.alloc(data.length)));
    assert(await page.isDisabled('#rename'));
    await page.setInputFiles('#confirmCps',file('right.bin',data));
    await page.waitForFunction(()=>!document.querySelector('#rename').disabled);
    await page.fill('input.rx','433.500');
    await page.evaluate(b64=>{
      const tail=Uint8Array.from(atob(b64),x=>x.charCodeAt(0));
      Radio.Monitor.prototype.enter=async ready=>ready();
      Radio.Monitor.prototype.leave=async()=>{};
      Radio.Monitor.prototype.readFlash=async(start,count)=>{
        if(start!==928||count!==96)throw Error('range');
        return tail.slice();
      };
    },require('./fixture.cjs')(data.subarray(h)).subarray(0x3a0000).toString('base64'));
    await page.click('#readMemory');
    await page.waitForSelector('tbody input.rx[readonly]');
    assert.equal(await page.inputValue('tbody input:not(.rx)'),'LOCAL');
    assert(await page.isDisabled('#rename'));
    await page.click('#cal');
    assert(await page.isVisible('#saveCal'));
    await page.click('#readCal');
    await page.waitForSelector('#saveCal');
    const saved=page.waitForEvent('download');await page.click('#saveCal');
    const acal=require('node:fs').readFileSync(await (await saved).path());
    assert.equal(acal.length,8292);
    await page.setInputFiles('#verifyCal',file('radio.acal',acal));
    await page.waitForFunction(()=>document.querySelector('#feedback').textContent==='Saved copy matches.');
    await page.click('#connect');
    await page.setInputFiles('#dump',file('radio.acal',acal));
    await page.waitForSelector('#saveCal');
    assert(await page.isDisabled('#rename'));
    await page.click('#cal');
    await page.setInputFiles('#dump',file('Test.bin',require('./fixture.cjs')()));
    await page.fill('#delta','125');await page.fill('#level','-2');
    const got=page.waitForEvent('download');await page.click('#saveRx');
    const record=require('node:fs').readFileSync(await (await got).path());
    assert.equal(record.length,16);
    await page.click('#resetRx');assert.equal(await page.inputValue('#delta'),'0');
    await page.setInputFiles('#loadRx',file('Test.arx',record));
    await page.waitForFunction(()=>document.querySelector('#delta').value==='125');
    assert.equal(await page.inputValue('#level'),'-2');
    await page.click('#lang');
    if(process.env.SCREENSHOT)await page.screenshot({path:process.env.SCREENSHOT});
    await page.setViewportSize({width:375,height:850});
    assert(await page.evaluate(()=>document.documentElement.scrollWidth<=375));
    await page.fill('#delta','2500');assert(await page.isDisabled('#saveRx'));
    assert.deepEqual(errors,[]);
    console.log('PASS desktop/mobile EN/RU CPS import, calibration preview, export, reset, import and bounds');
  }finally{await browser.close();}
})().catch(error=>{console.error(error);process.exitCode=1;});
