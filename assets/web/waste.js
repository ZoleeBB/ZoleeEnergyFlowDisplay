(()=>{'use strict';
const $=id=>document.getElementById(id);
let settings, status={}, busy=false, loading=false, hu=true, valid=false, generation=0, lastYear=-1;
let manual=null, manualDirty=false, manualBusy=false, selectedYear=0, selectedDay=-1, iconUrls=null;
const t=(a,b)=>hu?a:b, message=x=>$('waste-message').textContent=x;
const custom=()=>$('provider').value==='custom';
const labelsHu=['Kommunális','Szelektív','Zöldhulladék','Fenyőfa','Papír','Műanyag és fém','Üveg','Konyhai biohulladék'];
const labelsEn=['Mixed waste','Recycling','Garden waste','Christmas tree','Paper','Plastic and metal','Glass','Kitchen biowaste'];
const short=['K','S','Z','F','P','M','Ü','B'], colors=['#238249','#d79d10','#4f9a4a','#267844','#216dc3','#d79d10','#188b99','#945522'];
const kind=k=>(hu?labelsHu:labelsEn)[k];
const recurrence=()=>hu?['Egyszeri','Heti','2 heti','3 heti','Havi (azonos dátum)']:['Once','Weekly','Every 2 weeks','Every 3 weeks','Monthly (same date)'];
const manualMessage=x=>$('manual-status').textContent=x;
async function api(url,body){
 const r=await fetch(url,body===undefined?{cache:'no-store'}:{method:'POST',headers:{'Content-Type':'application/json','X-Zolee-Settings':'1'},body:JSON.stringify(body)});
 if(!r.ok)throw Error('HTTP '+r.status); return r.json();
}
function updateSave(){
 $('save-calendar').disabled=loading||busy||manualBusy||(!custom()&&!valid&&$('enabled').checked)||manualDirty;
 $('manual-save').disabled=manualBusy||!manual;
 $('manual-year').disabled=manualBusy||!manual;
 $('manual-kinds').inert=manualBusy;$('calendar-months').inert=manualBusy;
 $('provider').disabled=manualBusy;
}
function options(id,values,selected){
 const el=$(id); el.replaceChildren(new Option(t('— válassz —','— select —'),''));
 for(const name of values)el.add(new Option(name,name));
 if(selected&&!values.includes(selected))el.add(new Option(selected,selected));
 el.value=selected||'';
}
async function locations(level, town='', street=''){
 const r=await api('/api/waste',{action:'locations',level,town,street});
 if(!r.ok)throw Error(t('A helylista nem elérhető.','Location list unavailable.'));
 return r.items;
}
async function place(p, from=0) {
 if(custom())return;
 const seq=++generation;loading=true;valid=false;updateSave();
 try {
  if(from===0){const towns=await locations('town');if(seq!==generation||custom())return;options('town',towns,p.town);if(p.town&&!towns.includes(p.town))throw Error(t('A mentett település nincs az aktuális naptárban.','Saved town is missing from this calendar.'));}
  const town=$('town').value;
  if(!town){options('street',[],'');options('district',[],'');return;}
  if(from<=1){const streets=await locations('street',town);if(seq!==generation||custom())return;options('street',streets,p.street);$('street').disabled=!streets.length;
    if(streets.length&&!$('street').value){options('district',[],'');return;}
    if(p.street&&!streets.includes(p.street))throw Error(t('Az utca nem található.','Street not found.'));
  }
  const street=$('street').value;
  const districts=street?await locations('district',town,street):[];
  if(seq!==generation||custom())return;
  options('district',districts,p.district);$('district').disabled=!districts.length;
  if(districts.length===1)$('district').value=districts[0];
  valid=!districts.length||districts.includes($('district').value);
 }catch(e){if(seq===generation)message(e.message);}
 finally{if(seq===generation){loading=false;updateSave();}}
}
function icon(k,small=false){
 if(iconUrls){
  const img=document.createElement('img');img.className=small?'waste-mini':'waste-type-icon';img.src=iconUrls[k];img.alt=kind(k);img.title=kind(k);return img;
 }
 const mark=document.createElement('span');mark.className='waste-fallback';mark.style.color=colors[k];mark.textContent=hu?short[k]:kind(k).slice(0,1);mark.title=kind(k);return mark;
}
async function loadIcons(){
 if(iconUrls)return;
 try{
  const r=await fetch('/api/waste/icons');if(!r.ok)return;
  const a=new Uint8Array(await r.arrayBuffer()), pixels=32*36;
  if(a.length!==8*pixels*3)return;
  iconUrls=Array.from({length:8},(_,k)=>{
   const canvas=document.createElement('canvas');canvas.width=32;canvas.height=36;
   const ctx=canvas.getContext('2d'),img=ctx.createImageData(32,36),start=k*pixels*3;
   for(let p=0;p<pixels;p++){const v=a[start+2*p]|(a[start+2*p+1]<<8);img.data[4*p]=Math.round((v>>>11)*255/31);img.data[4*p+1]=Math.round(((v>>>5)&63)*255/63);img.data[4*p+2]=Math.round((v&31)*255/31);img.data[4*p+3]=a[start+2*pixels+p];}
   ctx.putImageData(img,0,0);return canvas.toDataURL('image/png');
  });
 }catch(e){iconUrls=null;}
}
function legend(mask,id){
 const box=$(id);box.replaceChildren();
 for(let k=0;k<8;k++)if(mask&(1<<k)){const cell=document.createElement('span');cell.append(icon(k),document.createTextNode(kind(k)));box.append(cell);}
}
function statusText(){
 if(custom()){
  $('waste-status').textContent=t('Egyéni naptár — nincs internetes frissítés.','Custom calendar — no internet refresh.');
 }else{
  const time=status.last_sync?new Date(status.last_sync*1000).toLocaleString():'—';
  $('waste-status').textContent=(busy?t('Frissítés folyamatban…','Refreshing…'):'')+'\n'+t('Elérhető naptár éve: ','Catalog year: ')+(status.year||'—')+'\n'+t('Utolsó sikeres szinkron: ','Last successful sync: ')+time+(status.stale?'\n'+t('Figyelem: a mentett naptár elavult.','Warning: cached calendar is stale.'):'');
 }
 $('refresh-calendar').disabled=busy||settings?.waste.provider==='custom';
}
async function loadStatus(){
 try{
  status=await api('/api/waste');busy=status.busy;statusText();updateSave();
  legend(status.vertikal_kinds??15,'vertikal-kinds');
  const peers=$('slave-displays');peers.replaceChildren();
  if(!status.slaves.length)peers.textContent=t('Nincs párosított kijelző.','No paired displays.');
  for(const peer of status.slaves){const label=document.createElement('label'), box=document.createElement('input');label.className='waste-peer';box.type='checkbox';box.checked=peer.visible;
    box.onchange=async()=>{box.disabled=true;try{await api('/api/waste',{action:'slave',id:peer.id,revision:status.revision,visible:box.checked});}catch(e){message(e.message);}await loadStatus();};
    label.append(box,document.createTextNode(' '+peer.name));peers.append(label);
  }
  if(!custom()&&status.year&&status.year!==lastYear&&!busy){lastYear=status.year;await place({town:$('town').value,street:$('street').value,district:$('district').value});}
 }catch(e){message(e.message);}
}
function manualError(statusCode){
 if(statusCode===409)return t('Másik kliens módosította a naptárat. A mentés nem történt meg; töltsd újra.','Another client changed the calendar. Not saved; reload it.');
 if(statusCode===400)return t('Érvénytelen naptár vagy még nem szinkronizált eszközóra.','Invalid calendar or device clock not synchronized.');
 return t('A naptár vagy az SD-kártya átmenetileg nem elérhető. Próbáld újra.','Calendar or SD card temporarily unavailable. Try again.');
}
function markDirty(){
 manualDirty=true;manualMessage(t('Nem mentett módosítások.','Unsaved changes.'));updateSave();
}
function renderKinds(){
 const box=$('manual-kinds');box.replaceChildren();
 for(let k=0;k<8;k++){
  const label=document.createElement('label'),check=document.createElement('input');
  label.className='type-check';check.type='checkbox';check.checked=!!(manual.supported&(1<<k));
  check.onchange=()=>{
   const next=check.checked?manual.supported|(1<<k):manual.supported&~(1<<k);
   if(!next){check.checked=true;manualMessage(t('Legalább egy kezelt típust válassz.','Select at least one handled type.'));return;}
   manual.supported=next;markDirty();renderCalendar();
  };
  label.append(check,icon(k),document.createTextNode(kind(k)));box.append(label);
 }
}
function renderCalendar(){
 if(!manual)return;
 const entry=manual.years[selectedYear], y=entry.year, root=$('calendar-months');
 root.replaceChildren();
 $('manual-copy').disabled=manualBusy||selectedYear!==1||!manual.years[0].ready;
 if(!manualDirty)manualMessage(entry.ready?t('Mentett naptár.','Saved calendar.'):t('Erre az évre még nincs mentett program.','No saved schedule for this year.'));
 const locale=hu?'hu-HU':'en-GB', weekdays=hu?['H','K','Sze','Cs','P','Szo','V']:['M','T','W','T','F','S','S'];
 const today=new Date();
 for(let m=0;m<12;m++){
  const month=document.createElement('div');month.className='calendar-month';
  const heading=document.createElement('h3');heading.textContent=WasteManual.date(y,m,1).toLocaleDateString(locale,{month:'long',timeZone:'UTC'});
  const grid=document.createElement('div');grid.className='calendar-grid';
  for(const wd of weekdays){const cell=document.createElement('span');cell.className='calendar-weekday';cell.textContent=wd;grid.append(cell);}
  for(let n=0;n<(WasteManual.date(y,m,1).getUTCDay()+6)%7;n++){const cell=document.createElement('span');cell.className='calendar-empty';grid.append(cell);}
  for(let d=1;d<=WasteManual.monthDays(y,m);d++){
   const index=WasteManual.index(y,m,d), mask=WasteManual.mask(entry,index)&manual.supported;
   const day=document.createElement('button');day.type='button';day.className='calendar-day'+(mask?' has-event':'')+(today.getFullYear()===y&&today.getMonth()===m&&today.getDate()===d?' today':'');
   const title=WasteManual.date(y,m,d).toLocaleDateString(locale,{dateStyle:'full',timeZone:'UTC'});
   day.setAttribute('aria-label',title);day.title=title+' '+Array.from({length:8},(_,k)=>mask&(1<<k)?kind(k):'').filter(Boolean).join(', ');
   const number=document.createElement('span');number.textContent=d;day.append(number);
   if(mask){const icons=document.createElement('span');icons.className='calendar-icons';for(let k=0;k<8;k++)if(mask&(1<<k))icons.append(icon(k,true));day.append(icons);}
   day.onclick=()=>openDay(index);grid.append(day);
  }
  month.append(heading,grid);root.append(month);
 }
}
function repeatOptions(select,remove=false){
 select.replaceChildren();recurrence().forEach((label,i)=>select.add(new Option(remove&&i===0?t('Csak ezt az eseményt','Only this event'):label,String(i))));
}
function renderDay(){
 const entry=manual.years[selectedYear],day=selectedDay, date=new Date(WasteManual.date(entry.year,0,1).getTime()+day*86400000);
 $('manual-dialog-title').textContent=date.toLocaleDateString(hu?'hu-HU':'en-GB',{dateStyle:'full',timeZone:'UTC'});
 const box=$('manual-events'), mask=WasteManual.mask(entry,day);box.replaceChildren();
 if(!mask)box.textContent=t('Nincs rögzített szállítás.','No registered collection.');
 for(let k=0;k<8;k++)if(mask&(1<<k)){
  const line=document.createElement('div');line.className='manual-event';
  const title=document.createElement('div');title.className='manual-title';title.append(icon(k),document.createTextNode(kind(k)+(!(manual.supported&(1<<k))?t(' (kikapcsolva)',' (disabled)'):'')));
  const actions=document.createElement('div');actions.className='manual-event-actions';
  const select=document.createElement('select');select.setAttribute('aria-label',kind(k)+' '+t('törlés ismétlése','deletion recurrence'));repeatOptions(select,true);
  const remove=document.createElement('button');remove.type='button';remove.className='danger';remove.textContent=t('Törlés','Delete');remove.onclick=()=>{
   const r=Number(select.value);
   if(r&&!confirm(t('Az azonos típusú szállítások törlése a kiválasztott ciklusban az év végéig?','Delete matching collections on this cycle through year end?')))return;
   WasteManual.change(entry,day,k,r,true);markDirty();renderCalendar();renderDay();
  };
  actions.append(select,remove);line.append(title,actions);box.append(line);
 }
 const select=$('manual-kind');select.replaceChildren();
 for(let k=0;k<8;k++)if(manual.supported&(1<<k))select.add(new Option(kind(k),String(k)));
 repeatOptions($('manual-repeat'));
}
function openDay(day){if(manualBusy)return;selectedDay=day;renderDay();$('manual-dialog').showModal();}
$('manual-add').onclick=()=>{
 if(!manual||manualBusy||selectedDay<0)return;
 const select=$('manual-kind'), repeat=$('manual-repeat');
 if(select.value==='')return;
 WasteManual.change(manual.years[selectedYear],selectedDay,Number(select.value),Number(repeat.value),false);
 markDirty();renderCalendar();renderDay();
};
$('manual-close').onclick=()=>$('manual-dialog').close();
$('manual-dialog').addEventListener('close',()=>{selectedDay=-1;});
$('manual-year').onchange=()=>{selectedYear=Number($('manual-year').value);renderCalendar();};
$('manual-copy').onclick=()=>{
 if(!manual||manualBusy||selectedYear!==1||!manual.years[0].ready)return;
 if(!confirm(t('Az előző év aktív ismétléseinek hozzáadása? A már rögzített események megmaradnak.','Add the previous year’s active recurring collections? Existing events are kept.')))return;
 WasteManual.copy(manual.years[0],manual.years[1]);markDirty();renderCalendar();
};
async function loadManual(){
 if(manualBusy)return;
 manualBusy=true;updateSave();manualMessage(t('Betöltés…','Loading…'));
 $('manual-add').disabled=true;$('manual-copy').disabled=true;$('manual-reload').disabled=true;
 try{
  const r=await fetch('/api/waste/manual',{cache:'no-store'});if(!r.ok)throw Error(manualError(r.status));
  const decoded=WasteManual.decode(await r.arrayBuffer());
  await loadIcons();
  manual=decoded;manualDirty=false;selectedYear=0;
  $('manual-year').replaceChildren(...manual.years.map((y,i)=>new Option(String(y.year),String(i))));
  renderKinds();renderCalendar();
 }catch(e){manualMessage(e.message);}
 finally{manualBusy=false;$('manual-add').disabled=false;$('manual-reload').disabled=false;updateSave();if(manual){$('manual-copy').disabled=selectedYear!==1||!manual.years[0].ready;}}
}
$('manual-reload').onclick=()=>{if(!manualDirty||confirm(t('A nem mentett módosítások elvetése?','Discard all unsaved changes?')))loadManual();};
$('manual-save').onclick=async()=>{
 if(!manual||manualBusy)return;
 manualBusy=true;updateSave();$('manual-reload').disabled=true;$('manual-copy').disabled=true;
 // A kiválasztott év üres programja is szándékosan menthető.
 manual.years[selectedYear].ready=true;
 try{
  const bytes=WasteManual.encode(manual);
  const r=await fetch('/api/waste/manual',{method:'POST',headers:{'Content-Type':'application/octet-stream','X-Zolee-Settings':'1'},body:bytes});
  if(!r.ok)throw Error(manualError(r.status));
  const saved=await r.json();manual.revision=saved.revision;manualDirty=false;manualMessage(t('A naptár elmentve.','Calendar saved.'));
 }catch(e){manualDirty=true;manualMessage(e.message);}
 finally{manualBusy=false;updateSave();$('manual-reload').disabled=false;$('manual-copy').disabled=selectedYear!==1||!manual.years[0].ready;}
};
window.addEventListener('beforeunload',event=>{if(manualDirty){event.preventDefault();event.returnValue='';}});
async function providerChanged(){
 ++generation;loading=false;lastYear=-1;
 $('manual-editor').hidden=!custom();$('vertikal-fields').hidden=custom();$('refresh-calendar').hidden=custom();
 statusText();updateSave();
 if(custom()){
  if(!manual)await loadManual();
 }else if(status.year){lastYear=status.year;await place({town:$('town').value,street:$('street').value,district:$('district').value});}
 else if(settings?.waste.provider==='custom'){
  valid=!!$('town').value;
  message(t('A VERTIKAL helylistához mentsd a szolgáltatóváltást. Ha nincs mentett hely, kapcsold ki a funkciót a váltás idejére.','Save the provider change to access VERTIKAL. If no place is saved, disable the feature during the switch.'));
  updateSave();
 }
}
$('provider').onchange=async()=>{
 if(!custom()&&manualDirty){
  if(!confirm(t('Az egyéni naptár még nincs mentve. Elveted a módosításokat?','The custom calendar is not saved. Discard changes?'))){$('provider').value='custom';return;}
  manual=null;manualDirty=false;
 }
 await providerChanged();
};
$('refresh-calendar').onclick=async()=>{try{await api('/api/waste',{action:'refresh'});lastYear=-1;await loadStatus();}catch(e){message(e.message);}};
$('enabled').onchange=updateSave;
$('town').onchange=()=>place({street:'',district:''},1);
$('street').onchange=()=>place({district:''},2);
$('district').onchange=()=>{valid=!!$('district').value;updateSave();};
$('waste-form').onsubmit=async e=>{e.preventDefault();if(manualDirty||(!custom()&&!valid&&$('enabled').checked))return;
 try{loading=true;updateSave();const config=await api('/api/settings');const [h,m]=$('cutoff').value.split(':').map(Number);
 config.waste={enabled:Number($('enabled').checked),show_master:Number($('master').checked),cutoff_minute:h*60+m,provider:$('provider').value,town:$('town').value,street:$('street').value,district:$('district').value};
 const result=await api('/api/settings',config);message(result.message||t('Mentve. Újraindítás következhet.','Saved. Device may restart.'));}catch(e){message(e.message);}finally{loading=false;updateSave();}
};
(async()=>{try{
 settings=await api('/api/settings');hu=settings.project.language!=='en';if(!hu){document.documentElement.lang='en';$('heading').textContent='Waste calendar';$('refresh-calendar').textContent='Refresh calendar';document.querySelectorAll('[data-en]').forEach(x=>x.textContent=x.dataset.en);}
 const w=settings.waste;$('provider').value=w.provider;$('enabled').checked=!!w.enabled;$('master').checked=!!w.show_master;$('cutoff').value=String(Math.floor(w.cutoff_minute/60)).padStart(2,'0')+':'+String(w.cutoff_minute%60).padStart(2,'0');
 for(const k of ['town','street','district'])options(k,[],w[k]);await loadStatus();await providerChanged();setInterval(loadStatus,5000);
 }catch(e){message(e.message);}
})();
})();
