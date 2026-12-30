/* A valódi böngészős vezérlő kérései, szerkesztési/mentési határai. */
const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm');
const model=require('../assets/web/waste-manual-model.js');
const nodes=new Map();
class Element {
 constructor(tag='div',text='',value=''){this.tag=tag;this.textContent=text;this.value=value;this.children=[];this.style={};this.events={};this.hidden=false;this.disabled=false;this.checked=false;}
 append(...nodes){this.children.push(...nodes);}
 replaceChildren(...nodes){this.children=nodes;if(this.tag==='select')this.value=nodes[0]?.value??'';}
 add(option){this.children.push(option);if(this.children.length===1)this.value=option.value;}
 setAttribute(key,value){this[key]=value;}
 addEventListener(key,fn){this.events[key]=fn;}
 showModal(){this.open=true;}
 close(){this.open=false;this.events.close?.();}
}
class Option extends Element{constructor(text,value){super('option',text,value);}}
for(const match of fs.readFileSync('assets/web/waste.html','utf8').matchAll(/<(\w+)[^>]*\bid="([^"]+)"/g))nodes.set(match[2],new Element(match[1]));
let store={revision:0,supported:15,years:[model.newYear(2026),model.newYear(2027)]},posts=0,conflict=false,settingsPosts=0,refreshes=0;
const config={project:{language:'hu'},waste:{enabled:1,show_master:1,cutoff_minute:480,provider:'custom',town:'',street:'',district:''}};
const wait=()=>new Promise(resolve=>setImmediate(resolve));
const env={
 console,Option,document:{getElementById:id=>{assert(nodes.has(id),id);return nodes.get(id);},createElement:tag=>new Element(tag),createTextNode:text=>text,documentElement:{},querySelectorAll:()=>[]},
 window:{addEventListener(){}},confirm:()=>true,setInterval(){},
 fetch:async(url,options={})=>{
  if(url==='/api/settings'){if(options.method==='POST')settingsPosts++;return {ok:true,json:async()=>structuredClone(config)};}
  if(url==='/api/waste'){if(options.method==='POST'){refreshes++;throw Error('Unexpected online request');}return {ok:true,json:async()=>({busy:false,year:0,slaves:[],vertikal_kinds:15})};}
  if(url==='/api/waste/icons')return {ok:false,status:503}; // Biztosított olvasható tartalékjelölés.
  assert.equal(url,'/api/waste/manual');
  if(options.method==='POST'){
   posts++;assert.equal(options.headers['X-Zolee-Settings'],'1');
   if(conflict)return {ok:false,status:409};
   const next=model.decode(options.body.buffer);assert.equal(next.revision,store.revision);
   store=next;store.revision++;
   return {ok:true,json:async()=>({revision:store.revision})};
  }
  return {ok:true,arrayBuffer:async()=>model.encode(store).buffer};
 }
};
(async()=>{
 vm.createContext(env);
 vm.runInContext(fs.readFileSync('assets/web/waste-manual-model.js','utf8')+'\n'+fs.readFileSync('assets/web/waste.js','utf8'),env);
 for(let i=0;i<5;i++)await wait();
 const get=id=>nodes.get(id);
 assert.equal(get('provider').value,'custom');
 assert.equal(get('refresh-calendar').hidden,true);
 assert.equal(get('calendar-months').children.length,12);
 assert.equal(get('manual-year').children.length,2);
 // January 1st: weekday header and offset, first day button.
 const jan=get('calendar-months').children[0].children[1];
 jan.children.find(x=>x.tag==='button').onclick();
 assert(get('manual-dialog').open);
 get('manual-kind').value='0';get('manual-repeat').value='1';get('manual-add').onclick();
 assert.equal(posts,0);
 assert(get('save-calendar').disabled);
 get('manual-close').onclick();
 await get('manual-save').onclick();
 assert.equal(posts,1);assert.equal(model.mask(store.years[0],0),1);assert.equal(model.mask(store.years[0],7),1);
 assert.equal(get('save-calendar').disabled,false);
 // Kikapcsolás megőrzi a már mentett eseményt.
 const checks=get('manual-kinds').children;checks[0].children[0].checked=false;checks[0].children[0].onchange();
 await get('manual-save').onclick();assert.equal(store.supported,14);assert.equal(model.mask(store.years[0],0),1);
 get('manual-year').value='1';get('manual-year').onchange();
 assert.equal(get('manual-copy').disabled,false);get('manual-copy').onclick();
 conflict=true;await get('manual-save').onclick();assert(get('save-calendar').disabled);assert.match(get('manual-status').textContent,/Másik kliens/);
 conflict=false;await get('manual-save').onclick();assert.equal(model.mask(store.years[1],6),1);assert.equal(refreshes,0);assert.equal(settingsPosts,0);
 console.log('PASS: actual custom editor, 12 months, add/copy, explicit save, disabled type, revision conflict, no internet refresh');
})().catch(error=>{console.error(error);process.exitCode=1;});
