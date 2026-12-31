// Rebuild the illustrated guide with synthetic data, without opening a device.
const {chromium}=require('playwright');
const assert=require('node:assert/strict');
const path=require('node:path');
const fs=require('node:fs');
(async()=>{
  const browser=await chromium.launch();
  try{
    fs.mkdirSync('docs/screens',{recursive:true});
    for(const lang of ['ru','en']){
      const page=await browser.newPage({locale:lang,viewport:{width:1200,height:960}});
      page.setDefaultTimeout(5000);
      await page.route('https://preview.invalid/**',route=>{
        const file=path.basename(new URL(route.request().url()).pathname);
        return file==='favicon.ico'?route.abort():route.fulfill({path:path.resolve('web',file)});
      });
      await page.addInitScript(()=>{
        const serial=new EventTarget();
        serial.requestPort=async()=>({open:async()=>{},setSignals:async()=>{},close:async()=>{}});
        Object.defineProperty(navigator,'serial',{value:serial});
      });
      await page.goto('https://preview.invalid/index.html');
      const capture=async name=>{
        await page.evaluate(()=>document.activeElement.blur());
        await page.screenshot({fullPage:true,path:'docs/screens/'+lang+'-'+name+'.png'});
      };
      assert(await page.isVisible('#previewNote'));
      assert(await page.evaluate(()=>document.querySelector('.boot').naturalWidth===480));
      await capture('start');
      await page.click('#connect');
      await page.evaluate(async base64=>{
        const data=Uint8Array.from(atob(base64),x=>x.charCodeAt(0));
        Radio.Monitor.prototype.enter=async ready=>ready();
        Radio.Monitor.prototype.readFlash=async()=>data.slice();
        Radio.Monitor.prototype.leave=async()=>{};
        await serialAction('backup');
      },require('./fixture.cjs')().toString('base64'));
      assert(await page.isVisible('#download'));
      assert(await page.isDisabled('#flash'));
      await capture('backup');
      await page.click('#cps');
      await page.evaluate(()=>{
        const a=new Uint8Array(101996),v=new DataView(a.buffer),h=772;
        const text=(at,s)=>a.set(new TextEncoder().encode(s),at);
        text(0,'AUCTUSA6');text(h+24,'BF1802');text(h+96,'230MHz');
        a[h+248]=1;a[h+0x7348]=3;
        ['LOCAL','DIGITAL','MONITOR'].forEach((name,i)=>{
          const p=h+0x734c+44*i;
          text(h+0x1234c+20*i,name);a[p+2]=i===1?3:1;
          v.setUint32(p+4,433500000+12500*i,true);
          v.setUint32(p+8,433500000+12500*i,true);
        });
        Radio.readCps=async()=>a;
        return serialAction('read');
      });
      await page.waitForSelector('tbody');
      await page.evaluate(()=>{direct.cpsConfirmed=true;render();});
      assert(await page.isDisabled('#rename'));
      await capture('channels');
      await page.click('#cal');await page.fill('#delta','125');await page.fill('#level','-2');
      await capture('calibration');
      await page.close();
    }
    console.log('PASS online preview locks and bilingual guide screenshots');
  }finally{await browser.close();}
})().catch(err=>{console.error(err);process.exitCode=1;});
