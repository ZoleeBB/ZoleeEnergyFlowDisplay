(()=>{'use strict';
const $=id=>document.getElementById(id);
let settings, status={}, busy=false, loading=false, hu=true, valid=false, generation=0, lastYear=-1;
const t=(a,b)=>hu?a:b, message=x=>$('waste-message').textContent=x;
async function api(url,body){
  const r=await fetch(url,body===undefined?{cache:'no-store'}:{method:'POST',headers:{'Content-Type':'application/json','X-Zolee-Settings':'1'},body:JSON.stringify(body)});
  if(!r.ok)throw Error('HTTP '+r.status); return r.json();
}
function updateSave(){ $('save-calendar').disabled=loading||busy||(!valid&&$('enabled').checked); }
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
 const seq=++generation;loading=true;valid=false;updateSave();
 try {
  if(from===0){const towns=await locations('town');if(seq!==generation)return;options('town',towns,p.town);if(p.town&&!towns.includes(p.town))throw Error(t('A mentett település nincs az aktuális naptárban.','Saved town is missing from this calendar.'));}
  const town=$('town').value;
  if(!town){options('street',[],'');options('district',[],'');return;}
  if(from<=1){const streets=await locations('street',town);if(seq!==generation)return;options('street',streets,p.street);$('street').disabled=!streets.length;
    if(streets.length&&!$('street').value){options('district',[],'');return;}
    if(p.street&&!streets.includes(p.street))throw Error(t('Az utca nem található.','Street not found.'));
  }
  const street=$('street').value;
  const districts=street?await locations('district',town,street):[];
  if(seq!==generation)return;
  options('district',districts,p.district);$('district').disabled=!districts.length;
  if(districts.length===1)$('district').value=districts[0];
  valid=!districts.length||districts.includes($('district').value);
 }catch(e){if(seq===generation)message(e.message);}
 finally{if(seq===generation){loading=false;updateSave();}}
}
async function loadStatus(){
 try{
  status=await api('/api/waste');busy=status.busy;
  const time=status.last_sync?new Date(status.last_sync*1000).toLocaleString():'—';
  $('waste-status').textContent=(busy?t('Frissítés folyamatban…','Refreshing…'):'')+'\n'+t('Elérhető naptár éve: ','Catalog year: ')+(status.year||'—')+'\n'+t('Utolsó sikeres szinkron: ','Last successful sync: ')+time+(status.stale?'\n'+t('Figyelem: a mentett naptár elavult.','Warning: cached calendar is stale.'):'');
  $('refresh-calendar').disabled=busy;updateSave();
  const peers=$('slave-displays');peers.replaceChildren();
  if(!status.slaves.length)peers.textContent=t('Nincs párosított kijelző.','No paired displays.');
  for(const peer of status.slaves){const label=document.createElement('label'), box=document.createElement('input');label.className='waste-peer';box.type='checkbox';box.checked=peer.visible;
    box.onchange=async()=>{box.disabled=true;try{await api('/api/waste',{action:'slave',id:peer.id,revision:status.revision,visible:box.checked});}catch(e){message(e.message);}await loadStatus();};
    label.append(box,document.createTextNode(' '+peer.name));peers.append(label);
  }
  if(status.year&&status.year!==lastYear&&!busy){lastYear=status.year;await place({town:$('town').value,street:$('street').value,district:$('district').value});}
 }catch(e){message(e.message);}
}
$('refresh-calendar').onclick=async()=>{try{await api('/api/waste',{action:'refresh'});lastYear=-1;await loadStatus();}catch(e){message(e.message);}};
$('enabled').onchange=updateSave;
$('town').onchange=()=>place({street:'',district:''},1);
$('street').onchange=()=>place({district:''},2);
$('district').onchange=()=>{valid=!!$('district').value;updateSave();};
$('waste-form').onsubmit=async e=>{e.preventDefault();if(!valid&&$('enabled').checked)return;
 try{loading=true;updateSave();const config=await api('/api/settings');const [h,m]=$('cutoff').value.split(':').map(Number);
 config.waste={enabled:Number($('enabled').checked),show_master:Number($('master').checked),cutoff_minute:h*60+m,provider:$('provider').value,town:$('town').value,street:$('street').value,district:$('district').value};
 const result=await api('/api/settings',config);message(result.message||t('Mentve. Újraindítás következhet.','Saved. Device may restart.'));}catch(e){message(e.message);}finally{loading=false;updateSave();}
};
(async()=>{try{settings=await api('/api/settings');hu=settings.project.language!=='en';if(!hu){document.documentElement.lang='en';$('heading').textContent='Waste calendar';$('refresh-calendar').textContent='Refresh calendar';document.querySelectorAll('[data-en]').forEach(x=>x.textContent=x.dataset.en);}
 const w=settings.waste;$('enabled').checked=!!w.enabled;$('master').checked=!!w.show_master;$('cutoff').value=String(Math.floor(w.cutoff_minute/60)).padStart(2,'0')+':'+String(w.cutoff_minute%60).padStart(2,'0');
 for(const k of ['town','street','district'])options(k,[],w[k]);await loadStatus();setInterval(loadStatus,5000);
 }catch(e){message(e.message);}})();
})();
