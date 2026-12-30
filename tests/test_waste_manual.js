const assert=require('node:assert/strict');
const fs=require('node:fs');
const m=require('../assets/web/waste-manual-model.js');
const Y=m.newYear(2026), N=m.newYear(2027);
const idx=(year,month,day)=>m.index(year,month-1,day);
const event=(year,month,day,kind)=>!!(m.mask(year,idx(year.year,month,day))&(1<<kind));
// Heti, két- és háromheti ismétlés: mindig az eredeti hétköznap.
m.change(Y,idx(2026,1,1),0,1,false);
m.change(Y,idx(2026,1,2),1,2,false);
m.change(Y,idx(2026,1,3),2,3,false);
assert(event(Y,1,8,0)&&event(Y,12,31,0)&&!event(Y,1,9,0));
assert(event(Y,1,16,1)&&!event(Y,1,9,1));
assert(event(Y,1,24,2)&&!event(Y,1,17,2));
// 31. kimarad a rövid hónapokban, márciusban folytatódik.
m.change(Y,idx(2026,1,31),4,4,false);
assert(event(Y,1,31,4)&&!event(Y,2,28,4)&&event(Y,3,31,4));
m.change(Y,idx(2026,2,28),7,0,false);
assert(event(Y,2,28,7)&&!event(Y,3,28,7));
// Egy nap több típus, duplikáció nélkül. A törlés csak a célzott típusé.
m.change(Y,idx(2026,1,8),7,0,false);
m.change(Y,idx(2026,1,8),7,0,false);
assert.equal(m.mask(Y,idx(2026,1,8)),129);
m.change(Y,idx(2026,1,8),7,0,true);
assert.equal(m.mask(Y,idx(2026,1,8)),1);
// Egyszeri kivétel az utolsó heti napon sem törli az eredeti ismétlődést.
m.change(Y,idx(2026,12,31),0,0,true);
assert(!event(Y,12,31,0));
m.copy(Y,N);
assert(event(N,1,7,0)&&!event(N,1,1,0));
assert(event(N,1,1,1)); // 2026.12.18 + 14 nap = 2027.01.01
assert(event(N,1,16,2)); // 2026.12.26 + 21 nap
assert(event(N,1,31,4)&&event(N,3,31,4)&&!event(N,2,28,4));
assert(!event(N,2,28,7));
// Ciklikus törlés naptól előre, nem törli a korábbi napokat, az adott
// fázis megszüntetése után a következő évbe sem kerül vissza.
m.change(Y,idx(2026,7,3),1,2,true); // 2026.07.03 az eredeti kétheti ciklus
assert(event(Y,1,2,1)&&!event(Y,7,3,1)&&!event(Y,12,18,1));
const after=m.newYear(2027);m.copy(Y,after);
assert(!event(after,1,1,1));
const L=m.newYear(2028);
m.change(L,idx(2028,2,29),6,4,false);
assert(event(L,2,29,6)&&event(L,3,29,6));
m.change(L,idx(2028,6,29),6,4,true);
assert(event(L,5,29,6)&&!event(L,6,29,6)&&!event(L,12,29,6));
// Bináris közös formátum és tiltott típusok megőrzése.
const b=m.encode({revision:42,supported:17,years:[Y,N]});
assert.equal(b.length,m.SIZE);
const round=m.decode(b.buffer);
assert.equal(round.supported,17);
assert(event(round.years[0],2,28,7)); // kikapcsolt, de tárolt
assert.deepEqual(round.years[0].rules,Y.rules);
for(const i of [0,4,12,100,b.length-1]){
 const broken=b.slice();broken[i]^=1;assert.throws(()=>m.decode(broken.buffer));
}
assert.throws(()=>m.change(Y,365,0,1,false));
assert.throws(()=>m.change(Y,0,8,0,false));
if(process.argv[2])fs.writeFileSync(process.argv[2],b);
console.log('PASS: calendar recurrence, leap/day 31, duplicate removal, copy phases, deletion, disabled types, JS codec');
