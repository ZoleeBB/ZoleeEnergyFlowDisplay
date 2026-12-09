# OTA és helyi webfelület

## Automatikus éjféli rendszerfrissítés

A Beállítások → Frissítés → **Automatikus rendszerfrissítés éjfélkor** kapcsolóval
engedélyezhető. A `config.json` mezője `ota.auto_update` (0/1), alapértéke **0**.
A kapcsoló mentése újraindítást kér, de induláskor nem keres és nem telepít frissítést.

A működő kijelző minden előrehaladó **helyi napváltáskor** egyszer elindítja a
napváltási folyamatot. A statisztika mentése és alapállása után, a statisztikai
integrálási mintaköz végét megvárva (alapból 31 másodperc) **a készülék
újraindul**, és a frissítésellenőrzés már a friss rendszerindítás töredezettség
nélküli memóriájában fut. A Slave egy perccel később indul újra, így a Master
már fogadni tudja a BLE-kapcsolatát. Újraindítás nélkül fut le az ellenőrzés
akkor, ha a futó firmware még a visszaállítási ablakban van (frissen telepített,
nem véglegesített image), vagy ha épp másik OTA-művelet tart.

Az ellenőrzést egy állandó, induláskor létrehozott háttérfeladat végzi, amelynek
verme az RTC-területről megy, ezért nem fogyasztja a DMA-képes belső RAM-ot
([teljesítmény](performance.md)). Korábban minden kérés új taskot indított, és
pont a szűk pillanatban nem volt rá elég összefüggő belső RAM: ebből jött az
`OTA kézi indítás: nincs memória a háttérfeladathoz` üzenet. A kérés (napváltás,
webes „frissítések keresése" gomb, napváltási újraindítás utáni ellenőrzés) most
csak egy üzenetsorba kerül, és memóriahiány miatt nem hiúsulhat meg.

Az új firmware elsőként a saját stabil csatornát ellenőrzi:
[https://zolee.hu/firmware/energy-flow/stable.json](https://zolee.hu/firmware/energy-flow/stable.json).
Nincs eszközön tárolt GitHub-token vagy külön URL-beállítás. A korábbi
nyilvános GitHub-csatorna csak átmeneti tartalék a saját végpont
elérhetetlenségére; sérült manifest, eltérő ellenőrzőösszeg vagy nem újabb
kiadás esetén nem vált át másik forrásra.

- Csak szigorúan újabb, stabil `vMAJOR.MINOR.PATCH` verziót fogad el; draftot,
  előzetes kiadást, azonos verziót és downgrade-et nem telepít.
- A kiadásnak tartalmaznia kell a megfelelő nevű
  `ZoleeEnergyFlowDisplay-vX.Y.Z-ota.bin` (Master) vagy
  `ZoleeEnergyFlowDisplay-slave-4b-vX.Y.Z-ota.bin` (4B Slave), valamint a
  `SHA256SUMS.txt` fájlt.
  A még készülő, hiányos release-t kihagyja. Nem a USB ZIP-et tölti le.
- Mindkét forrás tanúsítvány- és hostname-ellenőrzött HTTPS-t használ. A
  zolee.hu csatorna csak rögzített verziójú, pontos URL-eken szolgálja ki a
  fájlokat, átirányítás nélkül. A manifest és a SHA256SUMS bejegyzéseinek
  egyeznie kell. A GitHub tartalékút megőrzi az engedélyezett GitHub-hostokat.
- A letöltés közvetlenül az inaktív OTA-partícióra kerül, korlátozott pufferrel;
  ellenőrzi a méretet, a firmware projektnevét és verzióját, a teljes fájl SHA-256
  ellenőrzőösszegét és az ESP-IDF image-validációját.
- SD-s eszközön az aktiválás előtt elmenti a statisztikát, de **SD-hiba nem
  akadályozza meg a frissítést**: a sikertelen mentés naplóba kerül, a már
  ellenőrzött firmware aktiválása és az újraindítás lefut. Hibás kártyára a
  napi statisztika úgysem írható ki, viszont enélkül korábban csak hardveres
  reset maradt. A már meglévő ötperces OTA-visszaállítási
  védelem megmarad. Korábban visszagörgetett azonos verziót automatikusan nem
  próbál újra; a következő újabb release-re vár, vagy kézi OTA használható.
  SD nélküli Slave-nél a mastertől kapott statisztika csak a Slave RAM-jában él;
  nincs helyi statisztikai fájlmentés. A beállítások és a párosítási profil külön,
  tartós NVS-ben vannak.
- Nincs párhuzamos kézi OTA, konfigurációmentés vagy webes újraindítás: ilyenkor
  a webes módosítás 409 választ ad, illetve a foglalt éjféli ellenőrzés kimarad.
- Közvetlen inverter módban a frissítő a már futó inverteres vagy időjárási HTTPS-kérés befejezésére legfeljebb 30 másodpercet vár. Ha a kérés még fut, az OTA-kísérlet kimarad és az eseménynaplóban látszik az oka. A frissítés az oldalon kézzel ismételhető. [Memóriahasználat](performance.md#közvetlen-inverter-és-a-v4-memóriakerete)
- A kapcsolódási hiba nem azonnal végleges: a letöltő 3 másodperc szünettel
  kétszer újrapróbálkozik, és ezt naplózza is. A TLS-kontextus pillanatnyi
  belső RAM-hiánytól is elbukhat, ezért érdemes megnézni a hiba melletti
  `OTA RAM` sort ([diagnosztika](automatic-update-diagnostics.md)).
- Internet/Wi-Fi hiányakor, végponti korlátozásnál vagy hibás/csonka letöltésnél
  a jelenlegi firmware marad. A következő helyi napváltáskor próbálkozik újra;
  nincs nappali ismétlés és nincs bekapcsoláskori bepótlás.

A művelet ideje alatt a kijelző statikus „Háttérfeladat miatt foglalt…”
üzenetre vált: nincs témabetöltés, animáció és SD-olvasás, így a mag, az SD és
a hálózat a letöltés rendelkezésére áll. A kaputelefon csengetése ilyenkor is
elsőbbséget kap, és a művelet végén a megszokott nézet magától felépül.

A naplóban megjelenik az ellenőrzés, az új verzió letöltése, a siker vagy a hiba.
Slave módban is használható, **de saját Wi-Fi és internet kell hozzá**; a master
Wi-Fi-beállítását és auto-update kapcsolóját PIN-es párosítás után automatikusan
átveszi. A Bluetooth-kapcsolat nem továbbít firmware-t. A sablonokat, az SD-konfigurációt,
a C6 firmware-t, a bootloadert és a partíciós táblát nem cseréli.
A 10,1 colos Master és a 4B Slave külön binárisokat kap ugyanazon stabil
csatornán. További hardverhez csak külön ellenőrzött kiadási variáns használható.

A HTTPS és a kiadáshoz mellékelt ellenőrzőösszeg a hálózati és fájlhibák ellen véd;
ez nem külön firmware-aláírás. A kiadási csatorna és a tárhely írási jogait
továbbra is védeni kell.

### Átállás már telepített eszközökön

A korábbi firmware még a GitHub Release-eket keresi. Először ellenőrizd a
zolee.hu tükör teljes kiadását és a témacsomagot. Az első átvezető stabil kiadás
mindkét célképe maradjon elérhető GitHubon, amíg az eszközök fel nem veszik.
A lemaradó eszközökre a megfelelő új `-ota.bin` a helyi `/update` oldalon
kézzel is feltölthető; első telepítésre továbbra is a hardverhez tartozó
USB-csomag való. A forrás privátra állítása csak a frissítési próba után
következzen.

Hostname:

`zolee-energy-flow-display`

Információs oldal:

`http://zolee-energy-flow-display.local/`

Firmware feltöltés:

`http://zolee-energy-flow-display.local/update`

## Hitelesítés

A `ota.username` és `ota.password` mezők közös HTTP Basic hitelesítést adnak az információs oldalhoz, az OTA feltöltéshez és az eszköz újraindításához, a sablonkezelőhöz és a diagnosztikához.

Ha mindkettő üres, nincs hitelesítés.

## Két OTA partíció

A firmware két alkalmazáspartíciót használ. Az új image először próbaállapotban indul.

| Hol indul a friss firmware? | Mikor véglegesül az OTA-kép? |
| --- | --- |
| Wi-Fi-t használó Master, bármely adatforrással | A kijelző IP-címet kap a Wi-Fi-hálózaton, és sikeresen szinkronizálja az óráját. |
| Első beállítás alatt álló 10,1″ vagy 4B kijelző | A panelen kiválasztott hálózat IP-címet ad, és a gyári NTP-kiszolgálóról sikerül az időszinkron. |
| Már beállított Bluetooth Slave, SD-vel vagy SD nélkül | A párosított Mastertől megérkezik a hiteles idő. A Slave saját Wi-Fi-je ehhez opcionális. |

A véglegesítés közben a 10,1″-es indulóképernyő még mutathatja a Loxone-kapcsolat felépítését vagy az első adatcsomagra várást. Az első mérés, a statisztika és a téma megjelenése külön követhető. [Az indulóképernyő viselkedése üzemmódonként](first-start.md#indulás-mentett-beállításokkal)

Első üzembe helyezéskor a beállító webfelület megvárja a próbakép elfogadását, mert az első mentés újraindítja az eszközt. A tájolás miatti tervezett újraindítás és a Slave kapcsolatfigyelője is figyelembe veszi a próbaidőt.

A szokásos ellenőrzési idő 5 perc. A már Slave módban induló, Masterre váró kijelző legfeljebb 20 percet kap, hogy a két eszköz egymást követő frissítésénél ismét létrejöhessen a kapcsolat.

Ha a feltételek nem teljesülnek, a bootloader visszaáll az előző működő firmware-re.

A visszaállás nyomot hagy: az alkalmazás az időtúllépéskor NVS-be írja, **melyik
feltétel hiányzott**, és a következő induláskor a rendszernaplóba kerül a nem
véglegesült verzió és ez az ok is. A Slave-en ez a két sor a kijelző
diagnosztikáján olvasható, mert ott nincs SD-re mentett napló. Ha a napló csak a
nem véglegesült verziót említi okkal együtt nem, akkor az új firmware már az
ellenőrzés előtt újraindult (például összeomlás miatt), és a bootloader állt
vissza.

## Információs oldal

Megjeleníti többek között:

- firmware verzió
- uptime
- IP cím
- Wi-Fi RSSI
- MQTT kapcsolat állapota
- utolsó érvényes mérési csomag ideje
- SD állapot
- reset oka
- legutóbbi fontos események / hibák

Az oldalon külön megerősítéssel újraindítható az eszköz.

A közös diagnosztika a `/diagnostics` és `/api/diagnostics` útvonalon érhető el. A `POST /api/energy` adatfogadás hitelesítés nélkül működik; [HTTP útmutató](http-input.md).

## Beállítások böngészőből

A `/settings` oldalon a `config.json` minden dokumentált paramétere módosítható. A `GET /api/settings` az aktuális beállításokat adja vissza, a jelszavakat `null` értékkel helyettesíti (nem küldi ki). A `POST /api/settings` JSON tartalmú, `X-Zolee-Settings: 1` fejlécet igényel; a `null` jelszó megtartja a korábbit, a nem üres szöveg módosítja, az üres szöveg törli.

Mentéskor a firmware ideiglenes fájlba ír, a tartalmat ugyanazzal a konfigurációs validátorral ellenőrzi, majd a régi fájlról biztonsági másolatot készít. Egy megszakadt fájlcsere esetén a korábbi `config.json.webbak` következő indításkor visszaállítható. A statisztikai mentési és integrációs paraméterek újraindítás nélkül érvényesülnek, minden más konfigurációváltozás automatikus újraindítást indít.

SD nélküli Slave-nél a validált JSON belső NVS-be kerül; a felső mérethatár
3072 bájt. A felület ezt a működést jelzi, és az adatfogadási módot Slave-re rögzíti.
A Wi-Fi/automatikus frissítés mastertől való öröklése mindkét Slave változatban azonos.

**Fontos:** A Basic Auth titkosítás nélkül, HTTP-n működik, ezért a beállításkezelést csak megbízható helyi hálózaton használd. Az üres adminisztrátori felhasználónév/jelszó azt jelenti, hogy a felület nincs védve.

## Biztonságos firmware-frissítés

A feltöltőoldal százalékos előrehaladást és egyértelmű siker/hiba üzeneteket mutat. SD-s eszközön az OTA firmware csak az utolsó statisztikai SD-mentés sikeres befejezése után aktiválódik. Kézi újraindítás előtt is azonnali mentés fut; ha ez sikertelen, az újraindítás elmarad és hibaüzenet jelenik meg. SD nélküli Slave esetén a statisztikai mentés nem végez fájlműveletet; az újraindulás után a master tölti vissza a diagramokat.

Az eseménynapló a legutóbbi 20 RAM-bejegyzést jeleníti meg. A napló az eszköz újraindításakor törlődik, nem tartós hibahistória.

A gyári Napi mérleg, Nyugodt otthon, Energiakör és Energiafőkönyv témák szín-/háttérjavításait az OTA után a kijelző a régebbi SD-sablonokon is alkalmazza. A teljesen új sablonfájlok telepítéséhez továbbra is a webes sablonkezelő vagy az SD-re másolás használható.

A v2-es Loxone mód OTA-ellenőrzése a működő webfelületet vizsgálta. A v4 OTA-képének elfogadási feltételeit a fenti táblázat mutatja. A v2.0.0 megőrzi a korábbi általános beállításokat; a Loxone-párosítás külön fájlban van. A régi szöveges Loxone nappálya-párosítás helyett négy numerikus állapotot kell választani; az MQTT/HTTP szöveges protokoll változatlan.
