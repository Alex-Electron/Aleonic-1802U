'use strict';
const $ = id => document.getElementById(id);
const strings = {
  cal:['Calibration','Калибровка'],calTitle:['Receiver adjustments','Поправки приёмника'],
  calIntro:['Open a 4 MiB backup. The factory data stays unchanged. Preview and save an RX profile locally. Applying profiles on the radio is not yet available.','Откройте копию Flash 4 МиБ. Заводские данные остаются без изменений. Здесь можно рассчитать поправки и сохранить профиль на компьютере. Применение на рации пока недоступно.'],
  openFlash:['Open flash backup','Открыть копию Flash'],factory:['Factory values · read only','Заводские значения · только чтение'],
  hz:['RX frequency offset, Hz','Поправка частоты RX, Гц'],
  db:['Displayed RSSI offset, dB','Поправка индикации RSSI, дБ'],
  saveRx:['Save RX profile','Сохранить профиль RX'],loadRx:['Open profile','Открыть профиль'],
  resetRx:['Reset offsets','Сбросить поправки'],
  range:['Use whole numbers. Total frequency correction ±2500 Hz, RSSI ±20 dB.','Используйте целые числа. Итоговая поправка частоты ±2500 Гц, RSSI ±20 дБ.'],
  wrong:['Damaged profile or different calibration.','Профиль повреждён или создан для другой калибровки.'],
  total:['Total RX correction','Итоговая поправка RX'],display:['Display adjustment','Поправка индикации'],bands:['Bands','Диапазоны'],

  package:['Firmware package','Комплект прошивки'], base:['Radio layout','Разметка'],
  fw:['Firmware','Прошивка'],cps:['Channel editor · CPS','Каналы · CPS'],
  title:['Back up your radio','Сохраните копию рации'],
  intro:['Connect one PL2303 cable and close other radio tools. Start the backup, then wait for READY before cycling power. The console reads 4 MiB and checks the layout.','Подключите один кабель PL2303 и закройте другие программы для рации. Запустите чтение. После READY выключите рацию на три секунды и включите. Программа проверит 4 МиБ Flash и разметку.'],
  backup:['Read flash & check layout','Считать Flash и проверить'],
  next:['Install on the test bench','Установка на стенде'],
  nextText:['Experimental. Save a second copy off the computer. Installation requires a supported backup in this session and the local --lab-write option. Keep power connected.','Экспериментальная функция. Скопируйте резервную копию на другой носитель. Нужны совместимая разметка, копия в текущем сеансе и локальный запуск с --lab-write. Не отключайте питание.'],
  flash:['Install firmware…','Установить прошивку…'],
  editor:['Channel names','Названия каналов'],
  cpsHelp:['Open a local AUCTUSA6 backup or read from a supported radio in programming mode. Edit names using up to 16 printable ASCII characters. Frequency and mode are read-only.','Откройте копию AUCTUSA6 или считайте совместимую рацию в режиме программирования. Названия содержат до 16 печатных символов ASCII. Частота и режим доступны для просмотра.'],
  read:['Read channels','Считать каналы'],import:['Open backup','Открыть копию'],
  name:['Name','Название'],mode:['Mode','Режим'],export:['Export CSV','Сохранить CSV'],save:['Save to radio…','Записать в рацию…'],
  log:['Activity','Журнал'],privacy:['Your backups stay on this computer. The display shows package information, not a live RF measurement.','Копии остаются на компьютере. На дисплее показаны данные комплекта. График декоративный.'],
  offline:['File mode. Cable access requires the local lab adapter.','Режим файлов. Для работы по кабелю нужен локальный адаптер.'],
  ready:['Ready. No serial port open.','Готово. Последовательный порт закрыт.'],
  invalid:['Invalid or incompatible backup','Неверный или несовместимый формат'],
  confirm:['Experimental write. Keep power connected. To confirm type','Экспериментальная запись. Не отключайте питание. Введите для подтверждения'],
  names:['Enter 1–16 visible ASCII characters','Введите от 1 до 16 печатных символов ASCII'],
  busy:['Working','Выполнение'],locked:['Read only','Только чтение'],enabled:['Lab writes','Запись на стенде'],
  disconnected:['Connection lost. If writing, keep power connected and check the terminal.','Связь потеряна. При записи не отключайте питание. Проверьте терминал.']
};
let lang = navigator.language.startsWith('ru') ? 1 : 0;
const t = key => strings[key][lang];
const secret = location.hash.slice(1);
if (secret) history.replaceState(null,'',location.pathname);
let state = null, rows = [], live = false, signature = '', notice = '';
function render() {
  if(factory)previewRx();
  document.documentElement.lang=lang?'ru':'en';
  $('lang').textContent=lang?'English':'Русский';
  document.querySelectorAll('[data-i]').forEach(e=>e.textContent=t(e.dataset.i));
  $('access').textContent=state?t(state.busy?'busy':state.write?'enabled':'locked'):'Offline';
  $('version').textContent=state?.version||'—';
  $('base').textContent=state?.base||'—';
  for(const id of ['read','backup','file']) $(id).disabled=id==='file'?!!state?.busy:!state||state.busy;
  $('flash').disabled=!(state?.write && state.ready && !state.busy);
  $('rename').disabled=!(live && state?.write && !state.busy);
  const out=document.querySelector('pre');
  const msg=notice || state?.log.join('\n') || t(state?'ready':'offline');
  if(out.textContent!==msg){out.textContent=msg;out.scrollTop=out.scrollHeight;}
}
function table(data,fromRadio) {
  rows=data;live=fromRadio;
  const body=document.querySelector('tbody');
  body.replaceChildren();
  rows.forEach(row=>{
    const tr=body.insertRow();
    tr.insertCell().textContent=row.index+1;
    const input=document.createElement('input');
    input.maxLength=16;
    input.value=row.name;
    input.setAttribute('aria-label','CH '+(row.index+1));
    tr.insertCell().append(input);
    tr.insertCell().textContent=(row.rx/1e6).toFixed(6);
    tr.insertCell().textContent=row.mode;
  });
  $('rows').hidden=!rows.length;
  render();
}
function parse(buffer) {
  const view=new DataView(buffer);
  const text=(i,n)=>new TextDecoder().decode(new Uint8Array(buffer,i,n)).split('\0')[0];
  const h=0x304;
  if(buffer.byteLength!==101996 || text(0,8)!=='AUCTUSA6'|| text(h+24,6)!=='BF1802'||text(h+96,6)!=='230MHz')throw Error(t('invalid'));
  const result=[];
  for(let i=0;i<1024;i++){
    const p=h+0x734c+44*i, mode=view.getUint8(p+2),rx=view.getUint32(p+4,true);
    if([1,3].includes(mode)&&rx>=1e8&&rx<=1e9)result.push({index:i,mode:mode===1?'FM':'DMR',rx,name:text(h+0x1234c+20*i,16)});
  }
  if(!result.length)throw Error(t('invalid'));
  return result;
}
const fields=()=>Array.from(document.querySelectorAll('tbody input'),e=>e.value);
$('file').onchange=async e=>{
  const file=e.target.files[0];if(!file)return;
  try {
    if(file.size!==101996)throw Error(t('invalid'));
    const data=parse(await file.arrayBuffer());notice=file.name;table(data,false);
  } catch(err){notice=err.message;table([],false);}
  e.target.value='';
};
$('export').onclick=()=>{
  const names=fields();
  const csv=['Channel,Name,RX_Hz,Mode',...rows.map((r,i)=>{
    const name=names[i].replace(/^([\s]*[=+@-])/,"'$1").replaceAll('"','""');
    return [r.index+1,'"'+name+'"',r.rx,r.mode].join(',');
  })].join('\r\n');
  const a=document.createElement('a');
  a.href=URL.createObjectURL(new Blob([csv],{type:'text/csv'}));
  a.download='Aleonic-channels.csv';a.click();setTimeout(()=>URL.revokeObjectURL(a.href),1000);
};
const headers={'X-Aleonic':secret,'Content-Type':'application/json'};
async function refresh(){
  try{
    const response=await fetch('/state',{headers});
    if(!response.ok)throw Error();
    state=await response.json();
    const key=JSON.stringify(state.channels);
    if(key!==signature){signature=key;table(state.channels,true);}
    if(notice===t('disconnected'))notice='';
  }catch{state=null;notice=t('disconnected');}
  render();
}
async function request(op){
  if(!state||state.busy)return;
  const data={};
  if(op==='rename'){
    const names=fields();
    data.edits={};
    for(const [i,row] of rows.entries()){
      if(names[i]===row.name)continue;
      if(!names[i].trim()||!/^[ -~]{1,16}$/.test(names[i])){notice=t('names');render();return;}
      data.edits[row.index]=names[i];
    }
    if(!Object.keys(data.edits).length)return;
  }
  if(op==='rename'||op==='flash'){
    const phrase=op==='flash'?'INSTALL '+state.version:'SAVE CPS';
    if(prompt(t('confirm')+' '+phrase)!==phrase)return;
    data.confirm=phrase;
  }
  notice='';state.busy=true;render();
  if(op==='read'||op==='rename'){signature='';table([],false);}
  try{
    const r=await fetch('/'+op,{method:'POST',headers,body:JSON.stringify(data)});
    if(!r.ok)notice='HTTP '+r.status;
  }catch{notice=t('disconnected');}
  await refresh();
}
for(const op of ['read','rename','backup','flash'])$(op).onclick=()=>request(op);
for(const id of ['fw','cps','cal'])$(id).onclick=()=>{
  $('firmware').hidden=id!=='fw';$('editor').hidden=id!=='cps';$('calibration').hidden=id!=='cal';
  for(const tab of ['fw','cps','cal'])$(tab).setAttribute('aria-pressed',String(tab===id));
};
let factory=null;
function previewRx(){
  if(!factory)return;
  const f=factory;
  $('values').textContent=t('bands')+' · '+f.bands+' · DAC '+f.trim+' · '+f.hz+' Hz · RSSI '+f.rssi+' dB · LNA '+f.lna+' dB';
  const hz=$('delta').valueAsNumber, db=$('level').valueAsNumber;
  try {
    const data=rxRecord(f,hz,db);
    $('preview').textContent=t('total')+' '+(f.hz+hz)+' Hz · '+t('display')+' '+db+' dB';
    $('saveRx').disabled=false;
    return data;
  }catch{
    $('preview').textContent=t('range');$('saveRx').disabled=true;
  }
}
function offsets(hz,db){$('delta').value=hz;$('level').value=db;previewRx();}
$('delta').oninput=$('level').oninput=previewRx;
$('resetRx').onclick=()=>{notice='';offsets(0,0);render();};
$('dump').onchange=async e=>{
  const file=e.target.files[0];if(!file)return;
  factory=null;$('settings').hidden=true;
  try{
    if(file.size!==4194304)throw Error();
    factory=factoryRx(await file.arrayBuffer());offsets(0,0);$('settings').hidden=false;notice=file.name;
  }catch{notice=t('invalid');}
  e.target.value='';render();
};
$('loadRx').onchange=async e=>{
  const file=e.target.files[0];if(!file)return;
  try{
    if(file.size!==16)throw Error();
    const d=rxLoad(factory,await file.arrayBuffer());offsets(d.hz,d.db);notice=file.name;
  }catch{notice=t('wrong');}
  e.target.value='';render();
};
$('saveRx').onclick=()=>{
  const data=previewRx();if(!data)return;
  const a=document.createElement('a');
  a.href=URL.createObjectURL(new Blob([data]));a.download='Aleonic-RX.arx';a.click();
  setTimeout(()=>URL.revokeObjectURL(a.href),1000);
};
$('lang').onclick=()=>{lang=1-lang;render();};
render();
if(secret&&location.hostname==='127.0.0.1'){refresh();setInterval(refresh,1200);}
