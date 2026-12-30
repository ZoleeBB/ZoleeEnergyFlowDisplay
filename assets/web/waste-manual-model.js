/* A szerkesztési síkok a böngészőben élnek; csak a Mentés küldi őket az eszközre. */
const WasteManual = (() => {
 const DAYS=366, PLANES=5, RULES=73, STRIDE=4+PLANES*DAYS+RULES, SIZE=12+2*STRIDE+4, DAY=86400000;
 const leap=y=>y%4===0&&(y%100!==0||y%400===0);
 const length=y=>leap(y)?366:365;
 const date=(y,m,d)=>new Date(Date.UTC(y,m,d));
 const index=(y,m,d)=>Math.round((date(y,m,d)-date(y,0,1))/DAY);
 const monthDays=(y,m)=>date(y,m+1,0).getUTCDate();
 const validKind=k=>Number.isInteger(k)&&k>=0&&k<8;
 const validRepeat=r=>Number.isInteger(r)&&r>=0&&r<PLANES;
 const newYear=y=>({year:y,ready:false,days:new Uint8Array(PLANES*DAYS),rules:new Uint8Array(RULES)});
 function crc(bytes,end){
  let c=0xffffffff;
  for(let i=0;i<end;i++){c^=bytes[i];for(let b=0;b<8;b++)c=(c>>>1)^((c&1)?0xedb88320:0);}
  return (~c)>>>0;
 }
 function decode(buffer){
  const b=new Uint8Array(buffer), v=new DataView(b.buffer,b.byteOffset,b.byteLength);
  if(b.length!==SIZE||String.fromCharCode(...b.slice(0,4))!=='ZWCM'||b[4]!==1||!b[5]||b[6]||b[7]||crc(b,SIZE-4)!==v.getUint32(SIZE-4,true))throw Error('Invalid calendar');
  const first=v.getUint16(12,true), years=[];
  if(first<2000||first>9998)throw Error('Invalid year');
  for(let i=0;i<2;i++){
   const off=12+i*STRIDE,y=v.getUint16(off,true);
   if(y!==first+i||b[off+2]>1||b[off+3])throw Error('Invalid year');
   const entry={year:y,ready:!!b[off+2],days:b.slice(off+4,off+4+PLANES*DAYS),rules:b.slice(off+4+PLANES*DAYS,off+STRIDE)};
   for(let p=0;p<PLANES;p++)for(let d=0;d<DAYS;d++)if(entry.days[p*DAYS+d]&&(!entry.ready||d>=length(y)))throw Error('Invalid date');
   if(!entry.ready&&entry.rules.some(Boolean))throw Error('Invalid rule');
   years.push(entry);
  }
  return {revision:v.getUint32(8,true),supported:b[5],years};
 }
 function encode(data){
  const b=new Uint8Array(SIZE),v=new DataView(b.buffer);
  b.set([90,87,67,77,1,data.supported]);v.setUint32(8,data.revision,true);
  data.years.forEach((y,i)=>{const off=12+i*STRIDE;v.setUint16(off,y.year,true);b[off+2]=Number(y.ready);b.set(y.days,off+4);b.set(y.rules,off+4+PLANES*DAYS);});
  v.setUint32(SIZE-4,crc(b,SIZE-4),true);
  return b;
 }
 function mask(year,day){
  let result=0;
  if(day<0||day>=length(year.year))return result;
  for(let p=0;p<PLANES;p++)result|=year.days[p*DAYS+day];
  return result;
 }
 function eachDate(year,day,repeat,visit){
  if(!Number.isInteger(day)||day<0||day>=length(year)||!validRepeat(repeat))throw Error('Invalid recurrence');
  if(repeat===0){visit(day);return;}
  if(repeat<4){for(let d=day;d<length(year);d+=7*repeat)visit(d);return;}
  const start=new Date(date(year,0,1).getTime()+day*DAY), n=start.getUTCDate();
  for(let m=start.getUTCMonth();m<12;m++)if(n<=monthDays(year,m))visit(index(year,m,n));
 }
 const offsets=[0,0,7,21,42];
 function ruleIndex(year,day,repeat){
  if(repeat<4)return offsets[repeat]+day%(7*repeat);
  return offsets[4]+new Date(date(year,0,1).getTime()+day*DAY).getUTCDate()-1;
 }
 function change(year,day,kind,repeat,remove){
  if(!validKind(kind))throw Error('Invalid type');
  const bit=1<<kind, affected=new Set();
  eachDate(year.year,day,repeat,d=>{
   if(remove){
    for(let p=0;p<PLANES;p++){
     if(repeat&&p&&(year.days[p*DAYS+d]&bit))affected.add(ruleIndex(year.year,d,p));
     year.days[p*DAYS+d]&=~bit;
    }
   }else year.days[repeat*DAYS+d]|=bit;
  });
  if(!remove&&repeat)year.rules[ruleIndex(year.year,day,repeat)]|=bit;
  // Egyszeri kivétel nem módosítja az ismétlési szabályt. Ciklikus
  // törlésnél a megszüntetett, hátralevő esemény nélküli szabály törlődik.
  if(remove&&repeat)for(const rule of affected){
   let active=false;
   for(let p=1;p<PLANES&&!active;p++)for(let d=day;d<length(year.year);d++)
    if((year.days[p*DAYS+d]&bit)&&ruleIndex(year.year,d,p)===rule){active=true;break;}
   if(!active)year.rules[rule]&=~bit;
  }
  year.ready=true;
 }
 /* Heti fázisok átvitele az évhatáron és havi dátumok. Az egyszeri
  * események, valamint az egyedi törlések nem öröklődnek. */
 function copy(source,target){
  if(target.year!==source.year+1||!source.ready)throw Error('Invalid source year');
  const n=length(source.year), next=length(target.year);
  for(let plane=1;plane<PLANES;plane++){
   if(plane<4){
    const step=7*plane;
    for(let phase=0;phase<step;phase++){
     const bits=source.rules[offsets[plane]+phase];
     if(!bits)continue;
     const start=(phase-n%step+step)%step;
     target.rules[offsets[plane]+start]|=bits;
     for(let d=start;d<next;d+=step)target.days[plane*DAYS+d]|=bits;
    }
   }else{
    for(let day=1;day<=31;day++){
     const bits=source.rules[offsets[4]+day-1];
     if(!bits)continue;
     target.rules[offsets[4]+day-1]|=bits;
     for(let m=0;m<12;m++)if(day<=monthDays(target.year,m))
      target.days[plane*DAYS+index(target.year,m,day)]|=bits;
    }
   }
  }
  target.ready=true;
 }
 return {DAYS,PLANES,SIZE,length,index,monthDays,date,newYear,decode,encode,mask,change,copy};
})();
if(typeof module!=='undefined'&&module.exports)module.exports=WasteManual;
