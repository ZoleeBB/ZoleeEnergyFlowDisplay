'use strict';
const ZIP_LIMIT=8388608;
function crc32(bytes){let crc=0xffffffff;for(const byte of bytes){crc^=byte;for(let i=0;i<8;i++)crc=(crc>>>1)^((crc&1)?0xedb88320:0);}return (crc^0xffffffff)>>>0;}
function safeAsset(name){return /^[a-z0-9_-]+\.png$/.test(name)&&name.length<=64;}
async function unpackZip(buffer){
 if(buffer.byteLength<22||buffer.byteLength>ZIP_LIMIT)throw Error('Hibás ZIP-méret');
 const v=new DataView(buffer),bytes=new Uint8Array(buffer),u16=p=>v.getUint16(p,true),u32=p=>v.getUint32(p,true);
 let end=-1;for(let p=bytes.length-22;p>=Math.max(0,bytes.length-65557);p--)if(u32(p)===0x06054b50&&p+22+u16(p+20)===bytes.length){end=p;break;}
 if(end<0)throw Error('Hibás ZIP');
 const count=u16(end+10),offset=u32(end+16),cdSize=u32(end+12);
 if(u16(end+4)||u16(end+6)||u16(end+8)!==count||!count||count>128||offset+cdSize!==end)throw Error('Nem támogatott ZIP');
 const files=new Map();let p=offset,total=0;
 for(let i=0;i<count;i++){
  if(p+46>end||u32(p)!==0x02014b50)throw Error('Hibás ZIP-könyvtár');
  const flags=u16(p+8),method=u16(p+10),crc=u32(p+16),compressed=u32(p+20),size=u32(p+24),n=u16(p+28),local=u32(p+42),mode=(u32(p+38)>>>16)&0xf000;
  if((flags&~(0x800|8|6))||(method!==0&&method!==8)||u16(p+34)||(mode&&mode!==0x8000)||!n||n>64||!size||size>2621440||(total+=size)>ZIP_LIMIT||p+46+n>end)throw Error('ZIP méretkorlát');
  const name=new TextDecoder('utf-8',{fatal:true}).decode(bytes.subarray(p+46,p+46+n));
  if((name!=='template.json'&&!safeAsset(name))||files.has(name))throw Error('Hibás ZIP útvonal vagy duplikáció');
  if(local+30>offset||u32(local)!==0x04034b50||u16(local+6)!==flags||u16(local+8)!==method||u16(local+26)!==n)throw Error('Hibás ZIP-fejléc');
  const start=local+30+n+u16(local+28);
  if(start+compressed>offset||new TextDecoder().decode(bytes.subarray(local+30,local+30+n))!==name)throw Error('Hibás ZIP-eltolás');
  let data=bytes.slice(start,start+compressed);
  if(method===8){
   let stream;try{stream=new DecompressionStream('deflate-raw');}catch(e){throw Error('A böngésző nem támogatja a ZIP előnézetet');}
   const reader=new Blob([data]).stream().pipeThrough(stream).getReader(),chunks=[];let length=0;
   try{while(true){const next=await reader.read();if(next.done)break;length+=next.value.length;if(length>size)throw Error('Hibás kicsomagolt ZIP-méret');chunks.push(next.value);}}catch(e){await reader.cancel().catch(()=>{});throw e;}
   data=new Uint8Array(length);let cursor=0;for(const chunk of chunks){data.set(chunk,cursor);cursor+=chunk.length;}
  }
  if(data.length!==size||crc32(data)!==crc)throw Error('ZIP CRC / méret');
  files.set(name,data);p+=46+n+u16(p+30)+u16(p+32);
 }
 if(p!==end||!files.has('template.json'))throw Error('Hiányzó template.json');
 if(count>34){const doc=JSON.parse(new TextDecoder('utf-8',{fatal:true}).decode(files.get('template.json')));if(doc.kind!=='loxone-home-resources'||doc.id!=='loxone-home')throw Error('Túl sok fájl normál témához');}
 return files;
}
function pngInfo(bytes){
 const signature=[137,80,78,71,13,10,26,10];if(bytes.length<45||signature.some((x,i)=>bytes[i]!==x))throw Error('Hibás PNG-aláírás');
 const v=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength),w=v.getUint32(16),h=v.getUint32(20);
 if(!w||!h||w>1280||h>800||bytes[24]!==8||![2,6].includes(bytes[25])||bytes[26]||bytes[27]||bytes[28])throw Error('Hibás PNG formátum');
 let p=8,ended=false;while(p+12<=bytes.length){let size=v.getUint32(p);if(p+12+size>bytes.length||crc32(bytes.subarray(p+4,p+8+size))!==v.getUint32(p+8+size))throw Error('Hibás PNG-ellenőrzőösszeg');
  let type=new TextDecoder().decode(bytes.subarray(p+4,p+8));if(p===8&&(type!=='IHDR'||size!==13))throw Error('Hibás PNG-fejléc');
  if(type==='IEND'){ended=size===0&&p+12===bytes.length;break;}p+=size+12;}
 if(!ended)throw Error('Hibás PNG-zárás');return {w,h,decoded:w*h*4};
}
function validateManifest(doc,files){
 if(!doc||doc.schema!==1||!Number.isInteger(doc.version)||doc.version<1||doc.version>65535||typeof doc.name!=='string'||new TextEncoder().encode(doc.name).length>80||!/^([a-z0-9_-]{1,32})$/.test(doc.id)||doc.id==='builtin')throw Error('Hibás sablonazonosító');
 const resources=doc.kind==='loxone-home-resources';
 if(resources){if(doc.id!=='loxone-home'||!Array.isArray(doc.icons)||(doc.version>=4?(doc.icons.length<1||doc.icons.length>96):doc.icons.length!==64)||new Set(doc.icons.map(icon=>icon.id)).size!==doc.icons.length||doc.icons.some(icon=>!/^([a-z0-9_-]{1,32})$/.test(icon.id)||icon.file!=='icon-'+icon.id+'.png'||!files.has(icon.file)))throw Error('Hibás Loxone-erőforráskatalógus');}
 if(resources&&(doc.version>=2?(!doc.consumer_backgrounds||doc.consumer_backgrounds.light!=='consumers-light.png'||doc.consumer_backgrounds.dark!=='consumers-dark.png'):doc.consumer_backgrounds!==undefined))throw Error('Hiányzó fogyasztói háttérpár');
 else if(!resources&&(doc.kind!==undefined||doc.id==='loxone-home'))throw Error('Fenntartott erőforrásazonosító');
 if(resources&&doc.audio_skins!==undefined&&(doc.version<4||!doc.audio_skins||typeof doc.audio_skins!=='object'||Object.keys(doc.audio_skins).length!==2||doc.audio_skins.light!=='audio-player-day.png'||doc.audio_skins.dark!=='audio-player-night.png'))throw Error('Hibás Audio-burkolatpár');
 const color=x=>/^#[0-9a-f]{6}$/i.test(x),types=['box','pulse','solar_disc','solar_arc','solar_timeline','label','value','image','weather','bar','gauge','flow','chart'];
 let encoded=0,decoded=0,assets=0;
 for(const [name,data] of files)if(name!=='template.json'){if(++assets>(resources?127:32))throw Error('Túl sok PNG-kép');const info=pngInfo(data);encoded+=data.length;if(['preview-light.png','preview-dark.png'].includes(name)){if(info.w>640||info.h>400)throw Error('Az előnézet legfeljebb 640×400 lehet');}else {decoded+=info.decoded;if(resources){const icon=doc.icons.find(icon=>icon.file===name);if(icon?(info.w!==96||info.h!==96):name==='loxone-logo.png'?(info.w>256||info.h>256):doc.audio_skins&&Object.values(doc.audio_skins).includes(name)?(info.w!==292||info.h!==200):!(doc.version>=2?['background-light.png','background-dark.png','consumers-light.png','consumers-dark.png']:['background-light.png','background-dark.png']).includes(name)||info.w!==1280||info.h!==800)throw Error('Hibás Loxone-erőforráskép');}}}
 if(resources&&files.size!==doc.icons.length+(doc.version>=2?6:4)+(doc.audio_skins?2:0)+(files.has('preview-light.png')?2:0))throw Error('Hiányzó Loxone-erőforráskép');
 if(files.has('preview-light.png')!==files.has('preview-dark.png'))throw Error('Mindkét előnézeti kép szükséges');
 if(encoded>(resources?6291456:5242880)||decoded>(resources?20971520:12582912)||files.get('template.json').length>65536)throw Error('Memóriakorlát túllépve');
 for(const mode of ['light','dark']){
  const scene=doc[mode];if(!scene||!color(scene.background)||!Array.isArray(scene.elements)||scene.elements.length>96)throw Error('Hiányzó vagy hibás világos/sötét nézet');
  for(const key of ['home_hotspot','grid_hotspot']){const hotspot=scene[key];
  if(hotspot&&(!['x','y','w','h'].every(key=>Number.isInteger(hotspot[key]))||hotspot.x<0||hotspot.y<0||hotspot.w<1||hotspot.h<1||hotspot.x+hotspot.w>1280||hotspot.y+hotspot.h>800))throw Error(key==='home_hotspot'?'Hibás ház érintési terület':'Hibás hálózat érintési terület');}
  if(scene.waste_calendar!==undefined){
   const w=scene.waste_calendar;
   if(!w||typeof w!=='object'||Array.isArray(w)||!Number.isInteger(w.x)||w.x<0||w.x>1072||!Number.isInteger(w.y)||w.y<0||w.y>762|| (w.replace_label!==undefined&&(typeof w.replace_label!=='string'||new TextEncoder().encode(w.replace_label).length>160)))throw Error('Hibás hulladéknaptár-elhelyezés');
   if(w.icons!==undefined){
    if(!w.icons||typeof w.icons!=='object'||Array.isArray(w.icons))throw Error('Hibás hulladéknaptár-ikonkészlet');
    for(const [key,file] of Object.entries(w.icons))if(!['truck','inactive','mixed','recycling','green','tree','paper','plastic_metal','glass','bio'].includes(key)||!safeAsset(file)||!files.has(file)||['preview-light.png','preview-dark.png'].includes(file))throw Error('Hibás hulladéknaptár-ikon');
   }
  }
  for(const [index,e] of scene.elements.entries()){
   if(!types.includes(e.type))throw Error('Nem támogatott elemtípus ('+mode+', #'+(index+1)+'): '+e.type+'. Firmware-frissítés szükséges.');
   if(!['x','y','w','h'].every(k=>Number.isInteger(e[k]))||e.x<0||e.y<0||e.w<1||e.h<1||e.x+e.w>1280||e.y+e.h>800)
    throw Error('Hibás elemhatár ('+mode+', #'+(index+1)+', '+e.type+'): '+e.x+','+e.y+' '+e.w+'×'+e.h);
   if(e.type==='solar_timeline'&&(e.w<480||e.h<132))throw Error('A napállás idővonal legalább 480×132 legyen');
   if(['value','flow','bar','gauge'].includes(e.type)&&typeof e.source!=='string')throw Error('Hibás adatforrás');
   for(const key of ['color','background','positive_color','negative_color','zero_color','shadow_color'])if(e[key]!==undefined&&!color(e[key]))throw Error('Hibás szín');
   if(e.foreground!==undefined&&(typeof e.foreground!=='boolean'||!['image','pulse'].includes(e.type)))throw Error('Hibás előtérréteg');
   if(e.soc_four_bands!==undefined&&(typeof e.soc_four_bands!=='boolean'||e.type!=='bar'||e.source!=='soc'))throw Error('Hibás SOC-színezés');
   if(['preview-light.png','preview-dark.png'].includes(e.file)||Object.values(e.files??{}).some(name=>['preview-light.png','preview-dark.png'].includes(name)))throw Error('Az előnézet nem lehet kijelzőikon');
   if(e.type==='image'&&(!safeAsset(e.file)||!files.has(e.file)))throw Error('Hiányzó PNG');
   if(e.type==='weather'&&e.files)for(const key of ['sunny','partly_cloudy','cloudy','rain','snow','night'])if(!safeAsset(e.files[key])||!files.has(e.files[key]))throw Error('Hiányzó időjárás ikon');
   if(e.type==='chart'&&!['production','consumption','grid','battery','soc','week','month','solar_hourly'].includes(e.kind))throw Error('Hibás grafikon típus');
   if(e.type==='flow'&&(!Array.isArray(e.points)||e.points.length<2||e.points.length>8||e.points.some(p=>!Number.isInteger(p.x)||!Number.isInteger(p.y)||p.x<0||p.y<0||p.x>=e.w||p.y>=e.h)))throw Error('Hibás áramlási pontok');
  }
 }
 return {encoded,decoded};
}
// A csomag a valódi LVGL-renderelővel készült képet tartalmazza.
function previewName(mode){return mode==='dark'?'preview-dark.png':'preview-light.png';}
function drawStoredPreview(canvas,bitmap){
 const ctx=canvas.getContext('2d');ctx.clearRect(0,0,canvas.width,canvas.height);
 if(bitmap)ctx.drawImage(bitmap,0,0,canvas.width,canvas.height);
}
if(typeof document!=='undefined'){
 const message=document.getElementById('message'),list=document.getElementById('list'),fileInput=document.getElementById('zip'),check=document.getElementById('check'),install=document.getElementById('install');
 /* Három külön visszajelzés: a ZIP-telepítés a gombok alatt, a telepített
  * témák műveletei a lista fölött, a GitHubos frissítés a saját szakaszában. */
 const installMessage=document.getElementById('install-message')||message;
 let activeMessage=message;
 let selected=null,verified=null,images=new Map(),generation=0,busy=false,energyDisabled=false,updateMap=new Map();
 /* A frissítési táblázat gombjai: a zár feloldásakor ezeket is engedni kell. */
 let updateRowButtons=[];
 /* Az előnézetek SD-ről olvasása lassú (eszközön 30-60 másodperc); amíg tart, a
  * telepítés és a GitHubos frissítés gombjai zárva maradnak, hogy a két
  * SD/hálózati munka ne akadjon össze.
  *
  * A zár a haladást figyeli, nem fix időt: minden betöltött előnézet kitolja a
  * határidőt. Így a teljes olvasás alatt zárva marad, viszont nem ragad be, ha
  * a képernyőn kívüli, halasztottan töltődő képek sosem adnak `load`/`error`
  * eseményt - ilyenkor az utolsó haladás után THUMB_IDLE_MS-mal feloldódik. Az
  * abszolút korlát a kórós esetekre való. A számláló generációhoz kötött, így a
  * korábbi listából befutó képek nem rontják el az aktuális számot. */
 const THUMB_IDLE_MS=20000,THUMB_MAX_MS=180000;
 let thumbs=0,thumbGeneration=0,thumbDeadline=0,thumbLimit=0,thumbTimer=null;
 function thumbsPending(){return thumbs>0&&Date.now()<thumbDeadline;}
 function thumbWatch(){if(thumbTimer)clearTimeout(thumbTimer);const left=thumbDeadline-Date.now();
  thumbTimer=left>0?setTimeout(()=>{thumbTimer=null;lock(busy);},left):null;}
 function thumbExtend(){thumbDeadline=Math.min(thumbLimit,Date.now()+THUMB_IDLE_MS);thumbWatch();}
 function thumbDone(generation){if(generation!==thumbGeneration)return;
  if(thumbs>0&&--thumbs===0){lock(busy);return;}
  /* Van még hátra, de halad: a zár marad, a határidő tolódik. */
  thumbExtend();lock(busy);}
 function loadThumb(t,holder){
  const img=new Image();img.alt=t.name+' előnézete';img.className='thumb-image';
  img.loading='lazy';img.decoding='async';img.style.opacity=0;holder.append(img);
  const generation=thumbGeneration;
  thumbs++;
  img.onload=()=>{img.style.opacity=1;thumbDone(generation);};
  img.onerror=()=>{img.remove();thumbDone(generation);}; // Régi csomag: szándékosan üres keret.
  img.src='/api/templates/preview?id='+encodeURIComponent(t.id)+'&mode=light&v='+encodeURIComponent(t.version??0);
 }
 async function refresh(){
  const r=await fetch('/api/templates',{cache:'no-store'});if(!r.ok)throw Error(r.status);
  const data=await r.json();
  /* A korábbi kérések képei eldobásra kerülnek; a lecserélt elemek már nem
   * biztos, hogy jeleznek, ezért a számlálót minden listafrissítés nullázza. */
  thumbs=0;thumbGeneration++;thumbLimit=Date.now()+THUMB_MAX_MS;
  thumbDeadline=Math.min(thumbLimit,Date.now()+THUMB_IDLE_MS);list.replaceChildren();
  energyDisabled=!!data.energy_flow_disabled;
  const warning=document.getElementById('energy-disabled-warning');if(warning)warning.hidden=!energyDisabled;
  for(const resource of data.resources||[]){
   const article=document.createElement('article');article.className='theme-card';
   const info=document.createElement('div');info.className='theme-info';
   const title=document.createElement('strong');title.textContent=energyDisabled?'Loxone Otthon-kártyák ✓':resource.name;
   const caption=document.createElement('small');caption.textContent=resource.installed===false?'A megjelenítéshez telepítsd a loxone-home.zip csomagot.':'Közös erőforráscsomag · v'+resource.version+' · a Loxone-oldalakhoz';
   const del=document.createElement('button');del.className='danger';del.textContent='Törlés';del.onclick=()=>{if(confirm('Törlöd a Loxone-oldalak közös erőforrásait?'))action('/api/templates/delete',resource.id);};
   const holder=document.createElement('div');holder.className='theme-thumb';
   info.append(title,caption);if(resource.installed!==false)info.append(del);if(energyDisabled){const link=document.createElement('a');link.href='/loxone';link.textContent='Otthon-kártyák beállítása';info.append(link);}article.append(holder,info);list.append(article);if(resource.installed!==false)loadThumb(resource,holder);
  }
  for(const [index,t] of data.templates.entries()){
   const article=document.createElement('article');article.className='theme-card';
   const holder=document.createElement('div');holder.className='theme-thumb';
   const info=document.createElement('div');info.className='theme-info';
   const title=document.createElement('strong');title.textContent=t.name+(t.id===data.active?' ✓':'');
   const upgrade=updateMap.get(t.id);if(upgrade&&upgrade.update){const badge=document.createElement('span');badge.className='update-badge';badge.textContent='Frissíthető: v'+upgrade.available;title.append(badge);}
   const caption=document.createElement('small');caption.textContent=t.id==='builtin'?'Mindig az első helyen':'Téma';
   const actions=document.createElement('div');actions.className='actions';
   const button=document.createElement('button');button.textContent=t.selectable===false?'Csak Loxone módban':'Aktiválás';button.disabled=t.selectable===false;button.onclick=()=>action('/api/templates/select',t.id);
   actions.append(button);
   if(t.id!=='builtin'){
    for(const [symbol,offset,tip] of [['↑',-1,'Fel'],['↓',1,'Le']]){
     const move=document.createElement('button');move.className='secondary';move.textContent=symbol;move.title='Mozgatás: '+tip;
     move.setAttribute('aria-label',t.name+' '+tip);
     move.disabled=index+offset<1||index+offset>=data.templates.length;
     move.onclick=async()=>{
      const ids=data.templates.map(item=>item.id),swap=index+offset;
      [ids[index],ids[swap]]=[ids[swap],ids[index]];
      await action('/api/templates/reorder',JSON.stringify(ids));
     };
     actions.append(move);
    }

    const del=document.createElement('button');del.className='danger';del.textContent='Törlés';
    del.onclick=()=>{if(confirm('Biztosan törlöd a sablont?'))action('/api/templates/delete',t.id);};
    actions.append(del);
   }
   info.append(title,caption,actions);article.append(holder,info);list.append(article);
   loadThumb(t,holder);
  }
  /* Az előnézetek még töltenek: a telepítés és a GitHubos frissítés zárva. */
  thumbWatch();lock(busy);
 }
 function lock(value,bar){busy=value;if(bar)activeMessage=bar;list.inert=value;list.setAttribute('aria-busy',String(value));message.className=activeMessage===message&&value?'working':'';installMessage.className=activeMessage===installMessage&&value?'working':'';
  const held=value||thumbsPending();
  fileInput.disabled=held;check.disabled=held||!selected;install.disabled=held||verified!==selected||!selected;
  const updateCheckButton=document.getElementById('update-check'),updateAllButton=document.getElementById('update-all');
  if(updateCheckButton)updateCheckButton.disabled=held||!!updatePoll;
  if(updateAllButton)updateAllButton.disabled=held||!!updatePoll;
  for(const button of updateRowButtons)button.disabled=held||!!updatePoll;
  const updateBar=document.getElementById('update-message');
  if(updateBar&&held&&!value&&!updateBar.textContent)updateBar.textContent='Előnézeti képek betöltése…';
  else if(updateBar&&!held&&updateBar.textContent==='Előnézeti képek betöltése…')updateBar.textContent='';}
 async function action(path,body,bar){const target=bar||message;if(busy)return;lock(true,target);target.textContent=path==='/api/templates/delete'?'Törlés folyamatban…':'Feldolgozás…';try{const r=await fetch(path,{method:'POST',headers:{'X-Zolee-Template':'1'},body});const text=await r.text();if(!r.ok)throw Error(text);target.textContent=text;await refresh();}catch(e){target.textContent=e.message;}finally{lock(false);}}
 fileInput.onchange=async()=>{const id=++generation;selected=null;verified=null;install.textContent='3. Telepítés';lock(false,installMessage);for(const image of images.values())image.close();images=new Map();document.getElementById('previews').hidden=true;
  try{const file=fileInput.files[0];if(!file)return;installMessage.textContent='Helyi előnézet készül…';const files=await unpackZip(await file.arrayBuffer());const manifest=JSON.parse(new TextDecoder('utf-8',{fatal:true}).decode(files.get('template.json'))),memory=validateManifest(manifest,files);if(energyDisabled&&manifest.id!=='loxone-home')throw Error('Ebben a módban csak a Loxone Otthon erőforráscsomag telepíthető.');
   const next=new Map();try{for(const mode of ['light','dark']){const name=previewName(mode),data=files.get(name);if(data)next.set(name,await createImageBitmap(new Blob([data],{type:'image/png'})));}}catch(e){for(const image of next.values())image.close();throw e;}
   if(id!==generation){for(const image of next.values())image.close();return;}images=next;selected=file;
   document.getElementById('metadata').textContent=manifest.name+' · v'+manifest.version+' · PNG: '+(memory.encoded/1048576).toFixed(2)+' MiB · becsült dekódolt képmemória: '+(memory.decoded/1048576).toFixed(2)+' MiB';
   for(const mode of ['light','dark'])drawStoredPreview(document.getElementById(mode),images.get(previewName(mode)));document.getElementById('previews').hidden=false;
   installMessage.textContent='Helyi előnézet kész. Következő lépés: ellenőrzés az eszközön.';
  }catch(e){if(id===generation)installMessage.textContent='Helyi ellenőrzés sikertelen: '+e.message;}finally{if(id===generation)lock(false);}};
 check.onclick=async()=>{if(!selected||busy)return;const file=selected;verified=null;lock(true,installMessage);installMessage.textContent='Az eszköz ellenőrzi a ZIP-et, telepítés nélkül…';
  try{const r=await fetch('/api/templates/validate',{method:'POST',headers:{'X-Zolee-Template':'1'},body:file});if(!r.ok)throw Error(await r.text());const report=await r.json();installMessage.textContent=report.message+' · v'+report.version+' · '+(report.decoded_image_bytes/1048576).toFixed(2)+' MiB';install.textContent=report.updating?'3. Meglévő téma frissítése':'3. Telepítés';if(report.valid&&report.installable&&file===selected)verified=file;}catch(e){installMessage.textContent=e.message;}finally{lock(false);}};
 install.onclick=async()=>{if(selected&&verified===selected){const file=selected;const updating=install.textContent.includes('frissítése');if(updating&&!confirm('A meglévő téma új csomaggal frissül. Folytatod?'))return;verified=null;await action('/api/templates/install',file,installMessage);lock(false);}};
 /* Gyári témák frissítése a GitHubról: az eszköz tölti le, a böngésző csak állapotot kér. */
 const updateCheck=document.getElementById('update-check'),updateAll=document.getElementById('update-all'),updateMessage=document.getElementById('update-message'),updateList=document.getElementById('update-list');
 let updatePoll=null;
 function renderUpdates(state){
  updateMap=new Map((state.items||[]).map(item=>[item.id,item]));
  const running=state.state==='checking'||state.state==='installing';
  updateMessage.textContent=state.error||state.message||'';updateMessage.className=running?'working':'';
  /* Ugyanaz a zár a gyűjtő- és a soronkénti gombokra: korábban az egyesével
   * indítás megkerülte az előnézet-betöltés alatti védelmet, a gyűjtőgomb
   * viszont zárva maradhatott. */
  const held=running||busy||thumbsPending();
  updateCheck.disabled=held;const pending=(state.items||[]).filter(item=>item.update);
  updateAll.hidden=!pending.length;updateAll.disabled=held;updateAll.textContent='Összes frissítése ('+pending.length+')';
  const body=updateList.tBodies[0]||updateList.createTBody();body.replaceChildren();updateList.hidden=!(state.items||[]).length;
  updateRowButtons=[];
  for(const item of state.items||[]){
   const row=body.insertRow();row.insertCell().textContent=item.name;
   row.insertCell().textContent=item.installed?'v'+item.installed:'nincs telepítve';
   row.insertCell().textContent='v'+item.available;
   const cell=row.insertCell();
   if(item.update||!item.installed){const button=document.createElement('button');button.type='button';button.textContent=item.installed?'Frissítés':'Telepítés';button.className=item.installed?'':'secondary';button.disabled=held;button.onclick=()=>startUpdate(item.id);cell.append(button);updateRowButtons.push(button);}
   else cell.textContent=item.status||(item.installed>item.available?'Helyi újabb':'Naprakész');
  }
 }
 async function pollUpdates(){
  try{const r=await fetch('/api/templates/updates',{cache:'no-store'});const state=await r.json();renderUpdates(state);
   if(state.state==='checking'||state.state==='installing'){updatePoll=setTimeout(pollUpdates,1500);return;}
   updatePoll=null;await refresh();
  }catch(e){updateMessage.textContent='Az állapot nem olvasható.';updatePoll=null;}
 }
 async function updateRequest(path,body){
  if(updatePoll)return;
  try{const r=await fetch(path,{method:'POST',headers:{'X-Zolee-Template':'1'},body});const state=await r.json();renderUpdates(state);}
  catch(e){updateMessage.textContent='Kapcsolati hiba.';return;}
  pollUpdates();
 }
 function startUpdate(id){if(id==='all'&&!confirm('Minden frissíthető téma letöltődik és települ. Folytatod?'))return;updateRequest('/api/templates/updates/install',id);}
 /* Régebbi/egyszerűsített oldalon (és a tesztkörnyezetben) a frissítési rész hiányozhat.
  * Oldalbetöltéskor nincs plusz kérés: az állapot csak a gomb megnyomására töltődik. */
 if(updateCheck&&updateAll&&updateList&&updateMessage){
  updateCheck.onclick=()=>{renderUpdates({state:'checking',message:'Ellenőrzés a GitHubon…',items:[]});
   updateRequest('/api/templates/updates/check');};
  updateAll.onclick=()=>startUpdate('all');
 }
 refresh().catch(()=>message.textContent='A sablonlista nem olvasható');
}
