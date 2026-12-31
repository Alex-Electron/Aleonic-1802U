'use strict';
const $ = id => document.getElementById(id);
const strings = {
  hold:['Pause after opening HOST to check PL2303 speed on macOS','Пауза после открытия HOST для проверки скорости PL2303 на macOS'],
  resume:['Continue reading','Продолжить чтение'],
  paused:['Port open. Check PL2303 speed now, then continue.','Порт открыт. Проверьте скорость PL2303 и нажмите «Продолжить чтение».'],
  readLive:['Read running Aleonic 0.18.7','Считать включённую Aleonic 0.18.7'],
  liveHelp:['0.18.7 only · Leave the radio on the home screen with PTT released and SCREEN → UART port set to HOST. Keep it on during both reads. This reads the current channel settings from RAM.','Только 0.18.7 · На рации выберите SCREEN → UART port → HOST. Вернитесь на главный экран, отпустите PTT. Оставьте рацию включённой до конца двух чтений текущих настроек из ОЗУ.'],
  liveStart:['Checking running Aleonic','Проверка включённой Aleonic'],
  unknownBuild:['Running Aleonic 0.18.7 not recognized.','Запущенная Aleonic 0.18.7 не распознана.'],
  notHome:['Return to the home screen and release PTT.','Вернитесь на главный экран и отпустите PTT.'],
  liveFail:['No HOST reply. Leave the radio on, select HOST and check the adapter speed.','Нет ответа HOST. Оставьте рацию включённой, проверьте режим HOST и скорость адаптера.'],
  noBytes:['No bytes received. Check power, side plugs and adapter speed. On macOS a PL2303 may ignore 921600.','Не получено ни байта. Проверьте питание, боковые штекеры и скорость адаптера. На macOS PL2303 может игнорировать 921600.'],
  noMarker:['Data arrived without a valid boot marker. Check HOST speed and power cycle after READY.','Данные поступили, но маркер запуска не найден. Проверьте скорость HOST и перезапустите рацию после READY.'],
  bootSeen:['Boot marker received. Checking radio…','Маркер запуска получен. Проверка рации…'],
  cancelWait:['Cancel','Отменить'],
  cancelled:['Read cancelled. Port released.','Чтение отменено. Порт освобождён.'],
  fromLive:['RAM · two reads match','ОЗУ · два чтения совпали'],
  rxBytes:['bytes received','байт принято'],
  seconds:['s left','с осталось'],
  rates:['Serial speed · Auto / manual','Скорость порта · Авто / вручную'],
  cpsRate:['CPS handshake, baud','Начальная скорость CPS, бод'],
  hostRate:['Flash / HOST, baud','Flash / HOST, бод'],
  rateHint:['Leave CPS empty for automatic detection. Data transfer uses 115200. HOST normally requires 921600. Manual rates must be supported by the radio and driver.','Оставьте CPS пустым для автопоиска. Данные передаются на 115200. Для HOST обычно требуется 921600. Ручную скорость должны поддерживать рация и драйвер.'],
  badRate:['Enter a positive integer baud rate.','Укажите скорость целым положительным числом.'],
  probe:['Checking CPS speed','Проверка скорости CPS'],
  transferTimeout:['CPS replied but data transfer timed out at 115200.','CPS ответил, но данные на скорости 115200 не получены вовремя.'],
  support:['Support Aleonic','Поддержать Aleonic'],
  splash:['Boot screen · lab build','Заставка · тестовая сборка'],
  guide:['Illustrated guide','Гайд со скриншотами'],
  previewNote:['Preview · No firmware release yet. Cable tests are pending. Online writes are disabled.','Предпросмотр · Прошивки для установки пока нет. Кабель ещё проходит проверку. Запись онлайн отключена.'],
  first:['1. Connect your cable','1. Подключите кабель'],
  startHelp:['Turn the radio off. Connect one PL2303 programming cable, close other radio tools, then choose the USB serial port above. Selecting a port does not identify the radio.','Выключите рацию. Подключите один кабель программирования PL2303. Закройте другие программы для рации и выберите USB-порт выше. Выбор порта ещё не подтверждает модель.'],
  connect:['Choose USB port','Выбрать USB-порт'],detach:['Disconnect','Отключить'],
  supported:['Web Serial · experimental','Web Serial · экспериментально'],
  unsupported:['Web Serial unavailable. Try desktop Chrome or Edge over HTTPS. File tools still work.','Web Serial недоступен. Попробуйте Chrome или Edge на компьютере через HTTPS. Работа с файлами доступна.'],
  selected:['Port selected','Порт выбран'],offlinePort:['No port','Нет порта'],
  download:['Save 4 MiB backup','Сохранить копию 4 МиБ'],match:['Verify saved file','Проверить сохранённый файл'],
  original:['Save original CPS','Сохранить исходный CPS'],
  noRelease:['No approved build for this radio. Flash writing is locked.','Для этой рации нет одобренной сборки. Запись прошивки заблокирована.'],
  saveFirst:['Save the backup, then select that saved file to verify it.','Сохраните копию и выберите сохранённый файл для сверки.'],
  backupOk:['Saved copy matches.','Сохранённая копия совпала.'],
  calError:['Backup read. Calibration not recognized. Installation blocked.','Копия считана. Калибровка не распознана. Установка заблокирована.'],
  boot:['READY · Turn off for 3 seconds, then turn on.','READY · Выключите на 3 секунды и включите.'],
  reading:['Reading flash','Чтение Flash'],second:['Second read','Повторное чтение'],
  recheck:['Checking current contents','Проверка текущих данных'],verify:['Readback','Обратное чтение'],
  writing:['Writing. Keep power connected.','Запись. Не отключайте питание.'],
  reboot:['Waiting for restart. Keep power connected.','Ожидание перезапуска. Не отключайте питание.'],
  rehearsal:['Testing without writing','Пробный прогон без записи'],
  complete:['Full flash readback verified. Check cold boot and reception.','Все 4 МиБ сверены. Проверьте холодный старт и приём.'],
  cpsRead:['Reading channels','Чтение каналов'],cpsOk:['Readback matches. After a cold start, read channels again to check persistence.','Обратное чтение совпало. После выключения и включения рации снова считайте каналы и проверьте сохранение.'],
  timeout:['Timeout. Check the cable, power and serial driver.','Нет ответа. Проверьте кабель, питание и драйвер порта.'],
  wrongRadio:['Unknown radio, layout or startup state.','Неизвестная рация, разметка или состояние запуска.'],
  badReply:['Unexpected response. Operation stopped.','Неожиданный ответ. Операция остановлена.'],
  ramMismatch:['RAM verification failed.','Проверка ОЗУ не прошла.'],
  bootWindow:['Startup window missed. Wait for normal boot before retrying a read.','Пропущен момент включения. Перед повторным чтением дождитесь обычной загрузки.'],
  crc:['Checksum mismatch.','Контрольные суммы не совпали.'],
  unplugged:['Cable disconnected.','Кабель отключён.'],restarted:['Unexpected restart.','Неожиданный перезапуск.'],
  protected:['Protected region check failed.','Ошибка проверки защищённой области.'],
  refused:['Radio refused the operation.','Рация отклонила операцию.'],
  unconfirmed:['Write unconfirmed. Keep power connected and do not retry.','Запись не подтверждена. Сохраните питание и не повторяйте запись.'],
  changed:['Contents differ from the backup. Start with a new read.','Данные отличаются от копии. Сначала считайте их заново.'],
  noChanges:['No changes.','Нет изменений.'],
  badHz:['Enter an RX frequency in the original band (136–174 or 400–480 MHz), in 10 Hz steps.','Введите частоту RX в исходном диапазоне (136–174 или 400–480 МГц) с шагом 10 Гц.'],
  cpsWarning:['The complete settings block will be rewritten. TX frequencies stay unchanged. Changed channels','Перезаписывается весь блок настроек. Частоты TX останутся прежними. Изменено каналов'],
  interrupted:['Unconfirmed operation in this browser. Do not retry. Keep power connected and contact support.','В браузере осталась незавершённая операция. Не повторяйте запись. Сохраните питание и обратитесь за помощью.'],
  browserLog:['No data goes to a server. Select a port to start or open a local file.','Данные не отправляются на сервер. Выберите порт или откройте локальный файл.'],

  cal:['Calibration','Калибровка'],calTitle:['Receiver adjustments','Поправки приёмника'],
  calIntro:['Choose the USB port, click Read calibration and wait for READY. Switch off for 3 seconds, then on. Or open a 4 MiB dump or ACAL file.','Выберите USB-порт, нажмите «Считать калибровки» и дождитесь READY. Выключите рацию на 3 секунды и включите. Можно открыть копию Flash 4 МиБ или файл ACAL.'],
  readCal:['Read calibration','Считать калибровки'],
  saveCal:['Save calibration backup','Сохранить копию калибровок'],
  calDetail:['ACAL stores the tuning data and image rejection table. Verify the download before disconnecting. RX offsets below are a separate local profile. No restore or write to the radio.','В ACAL сохраняются параметры настройки и таблица подавления зеркального канала. Сверьте файл до отключения. Поправки RX ниже сохраняются в отдельный профиль. Записи в рацию и восстановления нет.'],
  calReady:['Calibration read twice. Save the ACAL file under Calibration.','Калибровки считаны дважды. Сохраните файл ACAL в разделе «Калибровка».'],
  readMemory:['Read Aleonic flash','Считать из Flash Aleonic'],
  fromMemory:['Flash · read only','Flash · только чтение'],
  fromRadio:['Radio · two matching reads','Рация · два чтения совпали'],
  hostTimeout:['No HOST response. Check the power cycle after READY and driver support for the selected baud rate.','Нет ответа HOST. Проверьте включение после READY и поддержку выбранной скорости драйвером.'],
  noCps:['No standard CPS response. For Aleonic choose Read Aleonic flash and follow READY.','Нет ответа штатного CPS. Для Aleonic нажмите «Считать из Flash Aleonic» и следуйте подсказке READY.'],
  openFlash:['Open flash or ACAL','Открыть Flash или ACAL'],factory:['Factory values · read only','Заводские значения · только чтение'],
  hz:['RX frequency offset, Hz','Поправка частоты RX, Гц'],
  db:['Displayed RSSI offset, dB','Поправка индикации RSSI, дБ'],
  saveRx:['Save RX profile','Сохранить профиль RX'],loadRx:['Open profile','Открыть профиль'],
  resetRx:['Reset offsets','Сбросить поправки'],
  range:['Use whole numbers. Total frequency correction ±2500 Hz, RSSI ±20 dB.','Используйте целые числа. Итоговая поправка частоты ±2500 Гц, RSSI ±20 дБ.'],
  wrong:['Damaged profile or different calibration.','Профиль повреждён или создан для другой калибровки.'],
  total:['Total RX correction','Итоговая поправка RX'],display:['Display adjustment','Поправка индикации'],bands:['Bands','Диапазоны'],

  package:['Firmware package','Комплект прошивки'], base:['Radio layout','Разметка'],
  fw:['Firmware','Прошивка'],cps:['Channel editor · CPS','Каналы · CPS'],
  title:['2. Back up the radio','2. Сохраните копию рации'],
  intro:['Start reading. Wait for READY before turning on the radio. Keep this tab active for two full reads. Save and verify the file below.','Начните чтение. Включите рацию после READY. Оставьте вкладку активной до окончания двух чтений. Сохраните файл и сверьте его ниже.'],
  backup:['Read flash & check layout','Считать Flash и проверить'],
  next:['3. Install Aleonic','3. Установите Aleonic'],
  nextText:['Use a charged battery and stable power. After installation, check cold boot and open CPS to configure channels.','Зарядите аккумулятор и обеспечьте стабильное питание. После установки проверьте холодный пуск и откройте CPS для настройки каналов.'],
  flash:['Install firmware…','Установить прошивку…'],
  editor:['Channel settings','Настройка каналов'],
  cpsHelp:['Aleonic · Select the port, click Read Aleonic flash, wait for READY, switch off for 3 seconds and turn on. This reads saved channels only. Standard CPS uses normal startup. Open a CPS file or a 4 MiB dump to work offline.','Aleonic · Выберите порт, нажмите «Считать из Flash Aleonic», дождитесь READY, выключите рацию на 3 секунды и включите. Так читаются сохранённые каналы. Для штатного CPS включите рацию обычным способом. Без кабеля откройте CPS или копию Flash 4 МиБ.'],
  read:['Read standard CPS','Считать штатный CPS'],import:['Open backup','Открыть копию'],
  name:['Name','Название'],mode:['Mode','Режим'],export:['Export CSV','Сохранить CSV'],save:['Save to radio…','Записать в рацию…'],
  log:['Activity','Журнал'],privacy:['Your backups stay on this computer. The splash shows a development version.','Копии остаются на компьютере. На заставке показана версия для разработки.'],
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
const bridge=!!secret&&location.hostname==='127.0.0.1';
const onlinePreview=location.protocol!=='file:'&&!['127.0.0.1','localhost'].includes(location.hostname)&&!approvedReleases.length;
const direct={port:null,busy:false,backup:null,plan:null,confirmed:false,cps:null,cpsConfirmed:false,failed:false};
let state = null, rows = [], live = false, signature = '', notice = '';
function render() {
  if(factory)previewRx();
  $('guide').href='https://github.com/Alex-Electron/Aleonic-1802U/blob/main/docs/installation'+(lang?'.ru':'')+'.md';
  $('previewNote').hidden=bridge||!onlinePreview;
  document.documentElement.lang=lang?'ru':'en';
  $('lang').textContent=lang?'English':'Русский';
  document.querySelectorAll('[data-i]').forEach(e=>e.textContent=t(e.dataset.i));
  $('access').textContent=state?t(state.busy?'busy':state.write?'enabled':'locked'):'Offline';
  $('version').textContent=state?.version||'—';
  $('base').textContent=state?.base||'—';
  for(const id of ['read','backup','file']) $(id).disabled=id==='file'?!!state?.busy:!state||state.busy;
  $('flash').disabled=!(state?.write && state.ready && !state.busy);
  $('rename').disabled=!(live && state?.write && !state.busy);
  $('rates').hidden=$('portBar').hidden=$('first').hidden=bridge;
  if(!bridge)renderSerial();
  $('feedback').textContent=notice;
  $('feedback').hidden=!notice||bridge;
  const out=document.querySelector('pre');
  const msg=notice || state?.log.join('\n') || (!bridge&&direct.busy?$('stage').textContent:
    t(bridge?(state?'ready':'offline'):direct.port?'selected':'browserLog'));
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
    const rx=document.createElement('input');
    rx.className='rx';rx.inputMode='decimal';rx.value=(row.rx/1e6).toFixed(6);
    rx.readOnly=bridge||!fromRadio;rx.setAttribute('aria-label','RX '+(row.index+1));
    tr.insertCell().append(rx);
    tr.insertCell().textContent=row.tx?(row.tx/1e6).toFixed(6):'—';
    tr.insertCell().textContent=row.mode;
  });
  $('rows').hidden=!rows.length;
  render();
}
function parse(buffer,raw=false) {
  const view=new DataView(buffer);
  const text=(i,n)=>new TextDecoder().decode(new Uint8Array(buffer,i,n)).split('\0')[0];
  const h=raw?0:0x304;
  if(buffer.byteLength!==101224+h || (!raw&&text(0,8)!=='AUCTUSA6')|| text(h+24,6)!=='BF1802'||text(h+96,6)!=='230MHz')throw Error(t('invalid'));
  const result=[];
  for(let i=0;i<1024;i++){
    const p=h+0x734c+44*i, mode=view.getUint8(p+2),rx=view.getUint32(p+4,true);
    if([1,3].includes(mode)&&rx>=1e8&&rx<=1e9)result.push({index:i,tx:view.getUint32(p+8,true),mode:mode===1?'FM':'DMR',rx,name:text(h+0x1234c+20*i,16)});
  }
  if(!result.length)throw Error(t('invalid'));
  return result;
}
const fields=()=>Array.from(document.querySelectorAll('tbody input:not(.rx)'),e=>e.value);
$('file').onchange=async e=>{
  const file=e.target.files[0];if(!file)return;
  direct.cps=null;direct.cpsConfirmed=false;
  try {
    if(![4194304,101996,101224].includes(file.size))throw Error(t('invalid'));
    const bytes=await file.arrayBuffer();
    const data=file.size===4194304?parse(nvFile(bytes,3,101224).buffer,true):parse(bytes,file.size===101224);notice=file.name;table(data,false);
  } catch(err){notice=err.message;table([],false);}
  e.target.value='';
};
$('export').onclick=()=>{
  const names=fields();
  const csv=['Channel,Name,RX_Hz,Mode',...rows.map((r,i)=>{
    const name=names[i].replace(/^([\s]*[=+@-])/,"'$1").replaceAll('"','""');
    return [r.index+1,'"'+name+'"',Math.round(Number(document.querySelectorAll('.rx')[i].value.replace(',','.'))*1e6),r.mode].join(',');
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
for(const op of ['read','rename','backup','flash'])$(op).onclick=()=>bridge?request(op):serialAction(op);
for(const id of ['fw','cps','cal'])$(id).onclick=()=>{
  $('firmware').hidden=id!=='fw';$('editor').hidden=id!=='cps';$('calibration').hidden=id!=='cal';
  for(const tab of ['fw','cps','cal'])$(tab).setAttribute('aria-pressed',String(tab===id));
};
let factory=null,calCopy=null,calOrigin='';
function resetCalibration(){
  factory=calCopy=null;calOrigin='';$('settings').hidden=true;
}
function showCalibration(copy,origin){
  factory=copy.base;calCopy=copy.bytes;calOrigin=origin;
  offsets(0,0);$('settings').hidden=false;
}
$('saveCal').onclick=()=>{
  if(calCopy)download(calCopy,'Aleonic-DR1802U-'+factory.tag.toString(16).padStart(8,'0')+'-'+Date.now()+'.acal');
};
$('verifyCal').onchange=async e=>{
  const file=e.target.files[0],source=calCopy;e.target.value='';
  if(!file||!source)return;
  try{
    Radio.check(file.size===8292,'invalid');
    const copy=openCalibration(await file.arrayBuffer());
    Radio.check(source===calCopy&&Radio.equal(source,copy.bytes),'wrong');
    notice=t('backupOk');
  }catch{notice=t('invalid');}
  render();
};
$('running').hidden=bridge;
for(const id of ['readLive','readMemory','readCal']){
  $(id).hidden=bridge;
  $(id).onclick=()=>serialAction(id);
}
function previewRx(){
  if(!factory)return;
  const f=factory;
  $('calSource').textContent=(calOrigin===null?t('fromRadio'):calOrigin)+' · ACAL · '+f.tag.toString(16).padStart(8,'0');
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
  resetCalibration();
  try{
    if(![4194304,8292].includes(file.size))throw Error();
    const bytes=await file.arrayBuffer();
    showCalibration(file.size===8292?openCalibration(bytes):calibrationBackup(bytes),file.name);notice=file.name;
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
function renderSerial(){
  const d=direct, busy=d.busy, linked=!!d.port, canRead=linked&&!busy, canWrite=canRead&&!d.failed&&!onlinePreview;
  $('connect').disabled=busy||!navigator.serial;
  $('connect').textContent=t(linked?'detach':'connect');
  $('portStatus').textContent=t(linked?'selected':navigator.serial?'supported':'unsupported');
  $('access').textContent=t(busy?'busy':linked?'selected':'offlinePort');
  $('version').textContent=d.plan?.version||'—';
  $('base').textContent=d.backup?'4 MiB':'—';
  $('hold').disabled=busy;
  $('readLive').disabled=$('readMemory').disabled=$('readCal').disabled=$('backup').disabled=$('read').disabled=!canRead;
  for(const id of ['cpsRate','hostRate','saveCal','verifyCal','match','file','confirmCps','dump','loadRx','download','saveOriginal','export'])$(id).disabled=busy;
  $('proof').hidden=!d.backup;
  $('cpsCopy').hidden=!d.cps;
  $('flash').disabled=!(canWrite&&d.confirmed&&d.plan);
  $('eligibility').textContent=d.failed?t('interrupted'):!d.plan?t('noRelease'):t(d.confirmed?'backupOk':'saveFirst');
  $('rename').disabled=!(canWrite&&live&&d.cps&&d.cpsConfirmed);
  document.querySelectorAll('tbody input').forEach(e=>e.disabled=busy);
  $('blocked').hidden=!d.failed;
  $('activity').hidden=!busy;
}
function stage(text){
  $('stage').textContent=text;
  document.querySelector('pre').textContent=text;
}
function progress(key,n=0,total=1){
  $('progress').value=n/total;
  stage(t(key)+(total===1?'':' · '+n+' / '+total));
}
function download(data,name){
  const a=document.createElement('a');
  a.href=URL.createObjectURL(new Blob([data],{type:'application/octet-stream'}));
  a.download=name;a.click();setTimeout(()=>URL.revokeObjectURL(a.href),30000);
}
function detach(){
  direct.port=direct.backup=direct.plan=direct.cps=null;
  direct.confirmed=direct.cpsConfirmed=false;
  table([],false);
  resetCalibration();
  $('hash').textContent='';
}
$('connect').onclick=async()=>{
  if(bridge||direct.busy)return;
  notice='';
  if(direct.port){detach();render();return;}
  try{
    direct.port=await navigator.serial.requestPort({filters:[{usbVendorId:0x067b,usbProductId:0x2303}]});
  }catch(e){if(e.name!=='NotFoundError')notice=e.message;}
  render();
};
navigator.serial?.addEventListener('disconnect',e=>{
  if(e.target!==direct.port)return;
  if(!direct.busy)detach();else{direct.lost=true;if(!$('resume').hidden)$('cancelWait').click();}
  notice=t('unplugged');render();
});
$('download').onclick=()=>download(direct.backup,'Aleonic-Flash-'+Date.now()+'.bin');
$('saveOriginal').onclick=()=>download(direct.cps,'Aleonic-CPS-'+Date.now()+(direct.cps.length===101224?'.acps':'.bin'));
for(const [id,key,flag] of [['match','backup','confirmed'],['confirmCps','cps','cpsConfirmed']]){
  $(id).onchange=async e=>{
    const f=e.target.files[0],source=direct[key];
    e.target.value='';if(!source||!f||direct.busy)return;
    direct[flag]=false;
    try{
      const data=f.size===source.length&&new Uint8Array(await f.arrayBuffer());
      direct[flag]=!!data&&direct[key]===source&&Radio.equal(data,source);
      notice=t(direct[flag]?'backupOk':'changed');
    }catch{notice=t('invalid');}
    render();
  };
}
function edits(){
  const names=fields(),rx=document.querySelectorAll('.rx'),changes=[];
  rows.forEach((row,i)=>{
    const text=rx[i].value.trim().replace(',','.');
    Radio.check(/^\d{3}(\.\d{1,6})?$/.test(text),'badHz');
    const hz=Math.round(Number(text)*1e6),change={index:row.index};
    if(names[i]!==row.name)change.name=names[i];
    if(hz!==row.rx)change.hz=hz;
    if(change.name!==undefined||change.hz!==undefined)changes.push(change);
  });
  return changes;
}
const JOURNAL='aleonic.pending.v1';
function journal(op,step){
  if(op==='complete')localStorage.removeItem(JOURNAL);
  else localStorage.setItem(JOURNAL,JSON.stringify({op,step,at:Date.now()}));
}
function reportError(e){
  return Object.hasOwn(strings,e.message)?t(e.message):String(e.message||e);
}
async function serialAction(op){
  const d=direct;
  if(!d.port||d.busy)return;
  const link=new Radio.Link(d.port);
  let cpsRate,hostRate,timer;
  const cancel=$('cancelWait');
  function stopWaiting(){
    clearInterval(timer);cancel.hidden=true;cancel.onclick=null;
  }
  function cancellable(){
    cancel.hidden=false;
    cancel.onclick=()=>{stopWaiting();link.cancel();};
  }
  function waiting(){
    const until=performance.now()+45000;
    const tick=()=>stage(t('boot')+' · HOST '+hostRate+' · '+link.received+' '+t('rxBytes')+
      ' · '+Math.max(0,Math.ceil((until-performance.now())/1000))+' '+t('seconds'));
    tick();timer=setInterval(tick,500);cancellable();
  }
  let uncertain=false,changes;
  try{
    if(op==='flash'||op==='rename'){
      Radio.check(!onlinePreview&&!d.failed&&!localStorage.getItem(JOURNAL),'interrupted');
      if(op==='rename'){
        Radio.check(d.cps&&d.cpsConfirmed&&live,'saveFirst');
        changes=edits();
        Radio.edited(d.cps,changes);
      }else Radio.check(d.backup&&d.confirmed&&d.plan,'saveFirst');
      const phrase=op==='flash'?'INSTALL '+d.plan.version:'SAVE CPS';
      const msg=changes?t('cpsWarning')+' '+changes.length+'\n':'';
      if(prompt(msg+t('confirm')+' '+phrase)!==phrase)return;
    }
    d.busy=true;notice='';render();progress('selected');
    const partial=op==='readCal'||op==='readMemory';
    if(op==='readLive'){
      d.cps=null;d.cpsConfirmed=false;table([],false);
      hostRate=Radio.baud($('hostRate').value)??921600;
      await link.open(hostRate);
      if($('hold').checked){
        stage(t('paused'));cancel.hidden=false;$('resume').hidden=false;
        try{
          await new Promise((resolve,reject)=>{
            $('resume').onclick=()=>resolve();
            cancel.onclick=()=>reject(Error('cancelled'));
          });
        }finally{
          $('resume').hidden=true;$('resume').onclick=null;stopWaiting();
        }
      }
      stage(t('liveStart')+' · HOST '+hostRate);cancellable();
      const raw=await new Radio.Monitor(link).liveChannels((i,n)=>progress('cpsRead',i,n));
      Radio.check(!link.cancelled,'cancelled');
      const data=parse(raw.buffer,true);
      d.cps=raw;table(data,false);notice=t('fromLive')+' · '+t('saveFirst');
    }else if(op==='backup'||op==='flash'||partial){
      const m=new Radio.Monitor(link);
      if(op!=='flash'){
        d.plan=d.backup=d.cps=null;d.confirmed=d.cpsConfirmed=false;
        resetCalibration();table([],false);
        render();
      }
      hostRate=op==='flash'?921600:Radio.baud($('hostRate').value)??921600;
      await m.enter(waiting,hostRate,()=>{stopWaiting();progress('bootSeen');});
      stopWaiting();
      if(op!=='flash'){
        const start=partial?0x3a0:0,count=1024-start;
        const first=await m.readFlash(start,count,(i,n)=>progress('reading',i,n));
        const second=await m.readFlash(start,count,(i,n)=>progress('second',i,n));
        await m.leave();
        Radio.check(Radio.equal(first,second),'changed');
        if(op==='readMemory'){
          const raw=nvFile(first.buffer,3,101224);
          const data=parse(raw.buffer,true);
          try{showCalibration(calibrationBackup(first.buffer),null);}catch{resetCalibration();}
          d.cps=raw;table(data,false);notice=t('fromMemory')+' · '+t('saveFirst');return;
        }
        if(op==='readCal'){
          showCalibration(calibrationBackup(first.buffer),null);notice=t('calReady');return;
        }
        d.backup=first;
        $('hash').textContent='SHA-256 · '+await Radio.digest(first);
        try{
          showCalibration(calibrationBackup(first.buffer),null);
        }catch{notice=t('calError');return;}
        d.plan=await Installer.select(first,approvedReleases);
        notice=t('saveFirst');
      }else{
        await Installer.install(m,d.backup,d.plan,progress,(key,n)=>{
          journal(key,n);uncertain=key!=='complete';
        });
        d.plan=d.backup=d.cps=null;d.cpsConfirmed=d.confirmed=false;
        await m.leave();notice=t('complete');
        if(live)table([],false);
      }
    }else if(op==='read'){
      d.cps=null;d.cpsConfirmed=false;table([],false);
      const rate=Radio.baud($('cpsRate').value);
      const raw=await Radio.readCps(link,(i,n)=>progress('cpsRead',i,n),Radio.wait,{
        rate,auto:rate===null,
        probe:value=>stage(t('probe')+' · '+value),
        found:value=>{cpsRate=value;progress('cpsRead');}
      });
      d.cps=raw;table(parse(raw.buffer),cpsRate===9600);
      notice='CPS · '+cpsRate+' → 115200 · '+t('saveFirst');
    }else{
      d.cpsConfirmed=false;
      const raw=await Radio.writeCps(link,d.cps,changes,(key,i,n)=>{
        if(key==='writing'&&!uncertain){
          journal('CPS',1);uncertain=true;
          d.backup=d.plan=null;d.confirmed=false;
        }
        progress(key,i,n);
      });
      journal('complete');uncertain=false;
      d.cps=raw;table(parse(raw.buffer),true);notice=t('cpsOk');
    }
  }catch(e){
    notice=reportError(e);
    if(op==='read'&&e.message==='timeout')notice=t(cpsRate?'transferTimeout':'noCps');
    if(hostRate)notice='HOST '+hostRate+' · '+(e.message==='timeout'?t(op==='readLive'?'liveFail':'hostTimeout'):notice)
      +' · '+link.received+' '+t('rxBytes');
    if(uncertain){d.failed=true;notice+=' '+t('unconfirmed');}
    if(op==='flash')d.confirmed=false;
  }finally{
    stopWaiting();
    try{await link.close();}catch(e){notice+=' '+reportError(e);}
    if(d.lost){detach();d.lost=false;}
    d.busy=false;render();
  }
}
if(!bridge){
  try{direct.failed=!!localStorage.getItem(JOURNAL);}catch{ /* reads still work */ }
  window.addEventListener('beforeunload',event=>{
    if(direct.busy){event.preventDefault();event.returnValue=true;}
  });
}

for(const rate of Radio.speeds)$('baudList').append(new Option(String(rate)));
$('lang').onclick=()=>{lang=1-lang;render();};
render();
if(bridge){refresh();setInterval(refresh,1200);}
