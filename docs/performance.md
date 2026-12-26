# ESP32-P4 memória és képfrissítés

A célpanel a Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1, 32 MB PSRAM-mal. A firmware ESP-IDF 5.5.4, LVGL 9.5.0, esp_lvgl_adapter 0.6.4 és ESP-Hosted 1.4.7 verziókra épül. A változtatások nem módosítják a C6 társprocesszor firmware-ét, az SDIO streaming protokollt vagy a flash-partíciókat.

## Közvetlen inverter és a v4 memóriakerete

A 10,1″-es Master a meglévő 10 KiB-os főfeladatban olvassa a kiválasztott invertert. Az időjárást a meglévő 8 KiB-os OTA-feladat kéri le. A nem kiválasztott profilokhoz nem indul kapcsolat. A Victron GX helyi MQTT kliensének saját, 6144 bájtos verme és két 1024 bájtos puffere csak az aktív GX MQTT-profilhoz kell. A kézzel indított hálózati kereső 8192 bájtos ideiglenes vermét elsősorban RTC-memóriából kapja. Ha ott kevés a hely, belső RAM-ból próbálkozik. A befejezett feladat vermét a következő inverterciklus vagy az új keresés felszabadítja. Az eredménylista a keresés vége után egy perccel lejár.

| Terhelés | Mi korlátozza a memóriaigényt? | Mit ellenőriztünk? |
| --- | --- | --- |
| Gyártói felhő, Solplanet helyi HTTPS, Open-Meteo és automatikus OTA | Egyszerre egy rövid életű kimenő HTTPS-művelet kaphat helyet. Foglaltságkor az esedékes invertermérés és időjáráslekérés újrapróbálkozik. Az OTA elsőbbséget kap az új kérésekkel szemben, a már futóra legfeljebb 30 másodpercet vár. | Egyidejű próbálkozás, felszabadítás, OTA-várakozás és határidő. A sima helyi HTTP-lekérdezés foglalt HTTPS mellett is lefutott. A tartós MQTT/TLS-kapcsolat saját kapcsolatkezelést használ. |
| Inverter és időjárás JSON-válasza | A fogadópuffer legfeljebb 48 KiB adatot és a lezáró bájtot foglalja PSRAM-ban. A feldolgozó legfeljebb 20 szintet és 2048 csomópontos felső becslést enged. Túlméretes vagy időkereten túl érkező adatnál megszakítja a fogadást. | Egy 49 149 bájtos számsor a korábbi 64 bites gazdagépes mérésben 1 572 802 bájt csúcsfoglalást okozott a cJSON-ban. Ugyanez most a fa foglalása előtt kiesik. A 288 soros teljes AISWEI-nap kezelhető maradt. |
| Webes admin | A 15 másodperces inverterállapot-frissítés csak állapotmezőket kér. A kezdőlapi eseménylista 5440 bájtja csak a válasz idejére kerül PSRAM-ba. Mentéskor két 1216 bájtos köztes konfigurációmásolat kikerült a hívási láncból. | A valódi oldal Chromiumban, a HTTP-kezelő megszakított adatküldéssel és a beállításkezelés 283 szándékosan meghiúsított foglalással. Hibánál a tárolt jelszavak megmaradtak. |
| Nap pálya és témaváltás | Új SD-téma betöltése előtt felszabadul az előző csomag. A 09-es téma 26 RAW-képe együtt 6 350 917 bájt. Ugyanazon csomag nappali és éjszakai jelenetei újrahasználják a betöltött erőforrásokat. | Valódi LVGL 9.5 alatt 96 RGB565 témaváltás, valamint 100 életciklusváltás és 400 megjelenített oldal. A korongváltást mindkét háttérrel ellenőriztük. |
| Első indítás és 4B Slave | Hiányzó beállításrekordhoz nem foglalunk előre kb. 3 KiB-ot. A Wi-Fi-billentyűzet élettartama az első kapcsolódásig tart. Elfogadott firmware-en elmarad az átmeneti 4096 bájtos OTA-validáló verem. A 4B az igazolt Master-képességek szerint indít médiát. | A beüzemelő és OTA-állapotgép, a régi párosítás, a kapcsolatvesztés, valamint a korábban indított kaputelefon erőforrásainak elengedése módváltáskor. |

**Mit mutat a firmware-build?** Az ESP-IDF mindkét hardvernél kiírja a bináris OTA-méretét és az `idf.py size` régiónkénti linkerösszesítést. A szabad flash, a statikusan lefoglalt belső RAM és a futó program legkisebb szabad DMA-blokkja három külön mérték. A PR-ben közölt bájtértékekhez a CI-futás tartozik. A [kiinduló kapacitásmérés](direct-inverter-v4-plan.md) a v3.4.0 kiadás azonos partícióival hasonlítható össze.

**Mi vár még panelmérésre?** A fizikai inverteres üzemre jelenleg nincs mért DMA-minimum. A korábbi Loxone Audio-próbán a 20 795 bájt szabad belső RAM mellett csak 7936 bájtos egybefüggő blokk és 10 995 bájt szabad DMA volt. A Masteren a `/api/diagnostics/tasks` jelentést és a diagnosztika PSRAM-értékét érdemes ugyanazzal a konfigurációval rögzíteni nyugalomban, első és ismételt TLS-kézfogáskor, BLE Slave mellett, majd téma- és adatforrásváltás, valamint OTA után. A kiosztható legnagyobb DMA-blokk, az egyes feladatok legkisebb szabad verme és a visszaálló nyugalmi érték együtt mutatja meg a tényleges tartalékot. A 4B-n a soros diagnosztika és a Slave saját állapotjelzése használható.

## Gyári témák keresése és telepítése a Masteren

A webes kérés a már futó, 8192 bájtos `ota_check` feladat sorába kerül.
Az automatikus firmware-frissítés kikapcsolt állapotában is használható.
A kereséshez és telepítéshez így nem kell új, egybefüggő 8192 bájtos verem.
Például 21 479 bájt szabad belső RAM mellett a 7424 bájtos legnagyobb blokk
a korábbi indításhoz kevés volt. A képek elengedése elsősorban PSRAM-ot ad vissza.

A kijelző saját feladata a foglalt képernyőre váltáskor elengedi a téma,
az Otthon-oldal és a képgyorsítótár erőforrásait. A kaputelefon elsőbbséget élvez.
Ha 10 másodpercen belül nincs visszajelzés, a művelet letöltés nélkül megszakad.
Siker és hiba után is a normál kijelzőciklus tölti vissza az aktuális nézetet.
A 4B külön felületén nincs GitHub-tématelepítő, az OTA-feladat kódja közös.

A PNG-k hálózati puffere 32 KiB és egy tartalék bájt PSRAM-ban. A letöltő
blokkonként lezárja a fájlt és elengedi az SD-zárat. A teljes csomag
ellenőrzése és cseréje továbbra is a telepítő feladata. A korlát a letöltésre
vonatkozik, az ellenőrzéshez további memória kell. A statisztika és az
adatfogadás tovább fut. HTTPS-es inverter esetén a közös kapcsolatfoglalás
miatt egy mérés késhet. A firmware-frissítés és a témaművelet kizárják egymást.

Panelpróbán ismételd meg a keresést, egy téma és az összes frissítés telepítését,
majd próbálj megszakított Wi-Fi-kapcsolatot. Ellenőrizd a kiválasztott nézetet,
a statisztika mintáit, a hibás csomag régi verzióját és a naplózott szabad
vermet, DMA-t, valamint a diagnosztikában a legnagyobb szabad blokkot.
Az eseménynaplóban a veremminimum az OTA-feladat indulása óta mért érték.

## Kutatási alap és alkalmazott javítások

A [Waveshare hivatalos példatárának](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-X) `08_lvgl_demo_v9`, `09_video_lcd_display` és `10_mp4_player` példái PSRAM-ot és elkülönített grafikus/videó adatútvonalakat használnak. A kamera és MP4 példák képpuffert adnak át a kijelzőnek; ez nem ugyanaz a terhelés, mint PNG-dekódolás, méretezés, átlátszó rétegek és sok LVGL objektum újrarajzolása. A kameraminta beállított 50 FPS-e nem a jelen firmware mért sebessége.

Az [Espressif GUI útmutatója](https://docs.espressif.com/projects/esp-techpedia/en/latest/esp-friends/advanced-development/lcd-application-note/gui-optimization-summary.html) a dekódolási költség és a képkezelés optimalizálását javasolja. A témaképekből az LVGL saját rasterizálója belépéskor a tényleges megjelenítési méretű, alfa csatornás képet készít. Az animáció közben ez már 1:1 méretű kép; az időjárási variánsok első használatukkor készülnek el és újrahasználhatók. A gyorsítótár maximum 64 variáns / 6 MiB. Hibánál vagy a korlát túllépésekor az eredeti PNG-méretezési út működik. Témaváltáskor először törlődnek a régi objektumok, majd a cache-bejegyzések és a képpufferek; az SD-n tárolt PNG-k megmaradnak. A változatlan képforrás beállítását kihagyjuk, mert az LVGL `set_src` művelete újrarajzolást kérne.

A beépített témák háttere natív 1280×800 px. Az Energiautak, Műszerfal és Energiafőkönyv téma korábban 1024×640-es háttérrel érkezett, ezért belépéskor teljes képernyős `lv_snapshot` méretezés futott: a desktop mérésben (RGB565, `ZOLEE_THEME_SWITCH_BENCH=1`) ez 43–75 ms építési időt jelentett a többi téma ~4 ms-ával szemben. A natív képekkel a teljes témaváltás 73→51 ms (Energiautak), 92→41 ms (Műszerfal) és 50→49 ms (Energiafőkönyv); a kép a felső 797 sorban képpontra azonos a korábbival, csak az alsó két sor szélmintavételezése tér el. A natív háttereket a `ZOLEE_EXPORT_SCALED_BACKGROUNDS=<mappa>` preview-mód és a `tools/prepare_native_backgrounds.py` állítja elő a futásidejű raszterből. Saját témához is natív méretű hátteret ajánlunk.

### Előre dekódolt kép-segédfájlok

A panelen mért fázisidők szerint a témaváltás két nagy tétele a felépítés
(a méretezett ikonokhoz készülő LVGL-pillanatképek) és az első képkocka
(a háttér PNG-dekódolása): a Nap pálya témánál 7,7 s + 2,4 s. Mindkettő
ugyanazt a képpontsort állítja elő minden belépéskor, ezért egyszer, a
telepítéskor készítjük el, és az SD-re mentjük a PNG mellé.

- A jelenetek minden kép-változatához (fájl + megjelenítési méret) tartozik egy
  `<alap>-<szélesség>x<magasság>.raw` fájl: 32 bájtos fejléc és a képpontok.
  Átlátszatlan képnél RGB565, egyébként RGB565A8 (LVGL elrendezés: színsík,
  utána az alfa sík). Részletek: `main/app_template_raw.h`.
- A fejléc a forrás PNG méretét és a képpontok CRC32-jét őrzi: csomagcsere után
  a régi segédfájl érvénytelen, sérült kártyaadatnál pedig ugyanúgy a Rendszer
  nézetre esünk vissza, mint a PNG chunk-CRC hibájánál.
- Ha egy képhez minden használt mérethez van érvényes segédfájl, a PNG-t be sem
  olvassuk: a témaváltásból kimarad a dekódolás és a méretezés is, a dekódolt
  háttér pedig 4 MiB helyett 2–3 MiB PSRAM-ot foglal.
- A segédfájlokat külön, alacsony prioritású háttérfeladat készíti el:
  hívásonként egy fájl, lapozás és telepítés után néhány másodperc szünettel.
  Sikertelen írásnál minden a megszokott PNG-úton fut tovább, a következő
  körben újra próbálkozik.
- A dekódolás alatt a csomagot ki is cserélhetik: a kiírás előtt a feladat
  újra ellenőrzi a forrás PNG méretét és módosítási idejét, és eltérésnél
  eldobja az eredményt. Így telepítés közben sem keletkezhet a régi képből
  készült segédfájl az új könyvtárban.
- A zárakat a feladat a lehető legrövidebb ideig tartja. A katalógus zárja csak
  a téma nevének kiolvasásáig kell; a dekódolás tisztán CPU-munka, ezért alatta
  az SD-zár fel van engedve; a kiírás 64 KiB-os blokkokban megy, és a
  blokkhatáron félreáll, ha a kijelzőnek kell a kártya
  (`app_storage_request_priority()`). Korábban egyetlen 2 MB-os segédfájl fél
  percre elvette az SD-t a témabetöltés elől, az pedig a betöltés-figyelő
  időkorlátjába futott bele – frissítés után, amikor a segédfájlok épp
  hiányoznak, ez a kijelzőt tartós betöltés–tartalék hurokba vitte.
- A sorrend a költség szerint megy: először az éppen kiválasztott téma, azon
  belül a legnagyobb hiányzó kép (a két háttér). Ezek adják a betöltési idő
  túlnyomó részét, az ikonok elkészítése tized másodpercek.
- Az ütemezés az eredményt követi: elkészült fájl után 1,5 s, foglalt zár vagy
  félreállás után 2,5 s, kész készletnél 60 s a szünet. Korábban minden
  elmaradt próbálkozás egy percet aludt, így egyetlen lapozás is percekre
  megállította a segédfájlok elkészülését.
- A segédfájlok nem kerülnek a sablon ZIP-be, az ujjlenyomatba és az előnézeti
  képekbe; a csomag törlésekor a könyvtárral együtt eltűnnek.
- Frissítéskor a változatlan képek segédfájljai **megmaradnak**: a csere után a
  telepítő átmozgatja őket a régi könyvtárból, ha a forrás PNG bitre ugyanaz
  (méret, majd tartalom 4 KiB-os blokkokban), és ha az új leíró továbbra is
  használja azt a méretet. A FAT-on ez metaadat-művelet, adatot nem másolunk.
  Enélkül minden frissítés után újra el kellett készíteni a két 1280x800-as
  hátteret, és addig a betöltés a lassú PNG-úton ment. Ez a ZIP-es kézi
  telepítésre és a GitHubos frissítésre egyaránt él.
- Az ikonok átméretezése a telepítéskori bilineáris szűrővel készül, ezért az
  ikonok képpontjai néhány egységgel eltérhetnek a korábbi LVGL-skálázástól; a
  natív méretű háttér képpontra ugyanaz marad. A preview mindkét utat
  lefuttatja és összeveti (`ZOLEE_DISABLE_RAW=1` kapcsolja ki az asztali
  összehasonlításhoz).

### Témaváltás fázisidői a valódi panelen

Az asztali mérés (`ZOLEE_THEME_SWITCH_BENCH=1`) a gyors SSD és a desktop CPU
miatt nem mutatja meg a tényleges SD- és dekódolási időt, ezért minden
témaváltás végén a kijelző egyetlen összegző sort ír a soros naplóba és a webes
eseménynaplóba (Kezdőlap → eseménynapló):

```
Témaváltás 09-solar-journey: kép 95, SD 420, csere 12, felépítés 60, 1. képkocka 380, összesen 967 ms
```

- **kép**: a betöltőképernyő megjelenítése, a lecserélt téma erőforrásainak felszabadítása és a kötelező 85 ms várakozás.
- **SD**: a csomag beolvasása és ellenőrzése (`app_templates_load_pending`).
- **csere**: az előkészített téma átvétele és az LVGL-képleírók beállítása.
- **felépítés**: az LVGL objektumfa összeállítása (`template_build`).
- **1. képkocka**: a felépítés vége és az első kész frissítés között eltelt idő;
  **ebben fut a háttér PNG-dekódolása**, ezért tipikusan ez a legnagyobb tétel.
- **összesen**: a lapozástól az első kész képkockáig.

A mérés néhány időbélyeg és váltásonként egy naplósor; a 200 ms-os frissítési
körben nincs többletmunka. A további gyorsítás (például előre dekódolt RGB565
háttér az SD-n) csak ezekkel a számokkal együtt érdemes.

Témaváltáskor a betöltőképernyő felépítése után felszabadul a régi téma
LVGL-képgyorsítótára, PNG- és RAW-puffere, illetve JSON-leírója. Így a
következő SD-olvasás már használhatja ezt a memóriát. A Nap pálya két
1280×800-as RGB565A8 háttérfájlja fejléccel együtt egyenként 3 072 032 bájt.
Azonos téma nappali és éjszakai jelenete között a betöltött SD-csomag megmarad.
A korábbi működésben az SD-olvasás és az új háttér dekódolása a régi téma 4–10 MiB-os
dekódolt képei mellé kért PSRAM-ot: gyors oda-vissza lapozásnál elfogyhatott a hely,
a háttér dekódolása minden képkockán újra elbukott, és a kijelző használhatatlanul
lelassult. A betöltőképernyő a runtime szálban hat másodperces szakaszokat
figyel (foglalt katalógus/SD, elmaradt képkocka-visszajelzés vagy feldolgozatlan
előbetöltés). Időtúllépéskor a félkész `template_pending` nézet erőforrásait
felszabadítja; három sikertelen szakasz után nem blokkoló katalóguspróbával
ideiglenesen a beépített Rendszer nézetre vált. A beépített nézethez nem kell
SD-zár és az eredeti, mentett témaválasztást nem írja felül. Ha a tartalék
nézet is ismételten elakad, az OTA- és SD-műveletfoglalást tiszteletben tartó
újraindítás az utolsó védelem. A Loxone Otthon-oldalak külön betöltési
felügyelettel rendelkeznek; tartós hiba után normál főnézetre vagy logós
készenlétre térnek vissza.

**Terhelés:** a felügyelet a már meglévő UI-ciklusban fut, néhány
időbélyeget és kis méretű statikus állapotot használ; nem hoz létre új
nagy PSRAM-képpuffert, háttérfeladatot vagy folyamatos heap-mérést.
A médiapufferek csak a videó-/hangworker lezárása után szabadulnak fel,
az előző téma dekódolt cache-ének ürítése megmarad. Kivételes esetekben
a diagnosztikai naplózás és a tartalék nézet újraépítése többletmunkát
jelent; fizikai CPU-/FPS-, DMA-szabadblokk- és PSRAM-minimummérés nélkül
teljesítményregresszió nem zárható ki. A runtime saját szálában végzett
ellenőrzés blokkoló SD- vagy LVGL-hívást nem tud megszakítani.
[Loxone kaputelefon helyreállítása](intercom.md#kaputelefon-utáni-témahelyreállítás).

Nappali/éjszakai váltáskor az előző változat dekódolt képei (háttérképenként 1280×800 ARGB8888 = 4 MiB) elfoglalnák az új háttér dekódolásához szükséges PSRAM-ot, és sikertelen dekódolásnál a háttér elmaradt. A felépítés ezért a törölt objektumok után, az új jelenet előtt üríti a kép- és raszter-gyorsítótárat; az SD-ről beolvasott PNG-bájtok megmaradnak, nincs újraolvasás. A preview minden témánál ellenőrzi, hogy a váltás után a jelenet képei a saját változatukra mutatnak, és a teljes képernyős háttér valóban dekódolt képpontokat ad.

A 96 elemű sablon-geometriai tábla CPU által használt adat, nem DMA-puffer. Az ESP-IDF [külső BSS támogatásával](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32p4/api-guides/external-ram.html) PSRAM-ba kerül. A desktop mérésben mérete 234 240 bájt; a célplatform pontos mérete a firmware linker-térképéből ellenőrizhető. A 32 KiB belső memória-tartalék megmarad, nem növeljük a korábban indulási abortot okozó 64 KiB-ra.

Az ESP-Hosted [#144 hibajegye](https://github.com/espressif/esp-hosted-mcu/issues/144) ugyanezt az `sdio_rx_get_buffer` és TX foglalási hibát tárgyalja: az összes szabad heap mellett a DMA-képes memória fragmentációja is számít. A driver buildbeli másolatában egyetlen, statikus, 64 bájtra igazított 1 KiB belső DMA-ablak fogadja a streaming adatot; a teljes stream és a csomagmásolatok PSRAM-ban maradnak. Így a 3–6 KiB-os és nagyobb RX burstökhöz nem kell új összefüggő belső DMA-blokkot találni. A [CMD53 FIFO protokoll](https://docs.espressif.com/projects/esp-idf/en/v4.4/esp32/api-reference/protocols/esp_sdio_slave_protocol.html) szerint a cím az adott részolvasás tényleges adathosszát kódolja; a végső blokk kitöltését nem másoljuk a payloadba. PSRAM-foglalási hibánál a FIFO kiürül, az adatot eldobjuk, a következő stream fogadható. Az RX/TX sorok egyenként 8 eleműek a korábbi 20 helyett; ez csökkenti az egyidejű memóriaterhelést, nagy hálózati burstnél visszanyomást/eldobást okozhat.

A PPA gyorsítás továbbra is tiltott. Az adapter 0.6.4 PPA hang workaroundja és az IDF 5.5.4 driverének ellenőrzése alapján a bekapcsolás nem önálló konfigurációváltás: a korábbi hardveres elakadás és CPU/DMA cache-vonal ütközés miatt külön fizikai validálást igényel. A worker tickje és a watchdog védelme megmarad.

## v3 Master és Home-képek

A 10.1-es Master az F14-től újra `TRIPLE_PARTIAL` módban dolgozik, a panel
meglévő három pufferével és egy 80 000 bájtos PSRAM-részpufferrel. Az összes
részlet után kész képet ad át, CPU-forgatással és CPU-cache-visszaírással.
Az F11 teljes újrarajzolása megszüntette a villogást, de az F12/F13 után a
felhasználó erős akadozást és ritka érintésfelismerést jelzett. A 4B nem
forgatott kijelzőjének részleges útja változatlan.

Home-belépéskor az előző jelenet globális képcache-e is felszabadul. Az összes
aktív kép dekódolása még a kész oldal megjelenítése előtt történik, külön
birtokolt pufferbe. A 1280×800 RGB565 háttér 2 048 000 bájt. Legfeljebb 12
külön színes és 12 szürke 96×96 ARGB ikon, valamint a 167×167 logó együtt a
háttérrel 3 044 292 bájt dekódolt képadatot jelent, plusz a struktúrák és a
kódolt PNG-k. A dekódolás átmeneti memóriája ettől külön számít. A többi oldal
képei nem élnek vele párhuzamosan. Hibánál a teljes előtöltés visszavonódik.

A valódi LVGL-próba 32 biten és RGB565 felületen 100–100 ciklust, összesen
800 Home/fogyasztói oldalt renderel. A háttér képpontjait, a sérült háttér/ikon
visszavonását, állandó widget-/animációszámot és pufferfelszabadítást ellenőrzi;
a CI ASan-ja a memóriahozzáférést és szivárgást is vizsgálja.

## Ellenőrzés és hardveres mérés

A regressziós tesztek a tényleges RX patch kódblokkjait fordítják, majd 3072, 5632, 5633, 7 és 32768 bájtos burstöt, blokkvégi kitöltést, foglalási hibát, FIFO-ürítést és helyreállást vizsgálnak. A raster-cache előtti és utáni 16 teljes render összevetésében 11 kép képpontra azonos, az öt másikban a csatornánkénti eltérés maximum 1–2 színérték (alfa-kerekítés). A valódi LVGL preview mind a 18 témaváltozatot, időjárási variánsokat és ismételt lapozást ellenőrzi. Ezek nem mérnek fizikai panel-FPS-t vagy tartós Wi-Fi terhelést.

A `/diagnostics` és `/api/diagnostics` az összes szabad memória mellett a szabad belső RAM-ot (`free_internal_kib`), a bekapcsolás óta mért legkisebb szabad belső RAM-ot (`min_free_internal_kib`) és a legnagyobb szabad belső DMA-blokkot (`largest_dma_block_bytes`) is mutatja. A legkisebb érték azért kell, mert egy pillanatnyi mélypont (például egy TLS-kapcsolat felépítése) a 3 másodpercenkénti pillanatfelvételből nem látszik. A `/diagnostics` oldal alján, illetve a `/api/diagnostics/tasks` végponton a belső heap összesítője (szabad, valaha legkisebb, legnagyobb blokk, foglalt), a DMA-képes szabad memória és feladatonként a szabad verem is lekérdezhető. A feladatvermek mindig belső RAM-ból foglalódnak, ezért ez mutatja meg, hol fogy a szűkös belső RAM; tippelés helyett ezzel kell méretezni. Hardveren ezek értékeit érdemes összevetni indulás után és legalább 100 témaváltás, böngészős oldalfrissítések és adatküldés után. Az összes memória magas értéke önmagában nem bizonyítja a DMA-foglalások működését. Animációs FPS és késleltetés csak a készüléken végzett méréssel állítható.

A csomagban tárolt `preview-light.png` és `preview-dark.png` csak a webes
sablonkezelő képe. A runtime előtöltő kihagyja őket, nem foglalnak LVGL
asset-/raster-cache-t. A web a 480×300-as képeket közvetlenül, lusta betöltéssel
és verzióhoz kötött gyorsítótárazással mutatja; régi csomagnál nincs háttérletöltés
vagy második, közelítő rajzoló.

## Futásidejű terhelési adatok (v2.0.0)

A kijelző és a webes diagnosztika magonként jelzi a CPU becsült foglaltságát. Az ESP-timer mikrosekundumos, 64 bites FreeRTOS futásidő-számlálóiból, az idle idő különbségével, legalább két másodperces ablakban számolunk; az első ablak előtt nincs százalék. Ez feladatütemezési foglaltság, nem panel-FPS vagy külön Wi-Fi társprocesszor-terhelés. Nem listázzuk az összes taskot, és nem kérünk stack-vízjelet. A számlálás kis többletmunkát jelent minden taskváltásnál; pontos hardveres összehasonlítás szükséges.

A belső RAM és PSRAM adatai az allocator által kezelt teljes és szabad heapet jelentik; a sáv a foglalt arányt mutatja. A belső RAM-nál a legnagyobb DMA-blokk is megmarad. Az SD telítettségét a háttérben legfeljebb percenként frissítjük; a diagnosztika csak a gyorsítótárból olvas, LVGL-zár alatt nincs FAT-vizsgálat. SD-hibánál a sáv rejtett. A kezdeti FAT-szabadhelyszámítás nagy kártyán időigényes lehet, de nem a megjelenítőtask végzi.

## F12/F13 – visszatérő és indulás utáni navigáció

Az F12/F13 a `TRIPLE_FULL` módot megtartotta; ezt az F14 alább részleges
rajzolásra cseréli. A Home elődekódolt képei megmaradnak.
Az F12 33 ms-os animációja és kész frame utáni további 33 ms-os várakozása
eszközön akadozást okozott; ezt az F13 visszavonja. A refresh ismét 15 ms,
az animáció 16 ms periódusú, további frame-végi várakozás nélkül. A nehéz
görbék 50 ms-os kerete és a teljes eltelt idővel számolt mozgás megmarad.
Ez kért ütemezés, nem eszközön mért FPS vagy CPU-gyorsulás. Új puffer nincs.

A touch-adapter IRQ-k között az utolsó koordinátát ismétli. Az LVGL alap
3 px/minta sebességküszöbe minden ilyen mintánál törli a húzás összegét,
ezért a lassú vagy szaggatott mintavételű húzás elvész. A navigációhoz a
sebességküszöb nulla, az 50 px-es elmozdulásküszöb megmarad. A mozdulat
nem követel egyenletes mintasebességet, a kis remegés nem lapoz. Az
inputkötést egyszer végezzük, az animációs tick már nem járja be a callbackeket.

Az új regresszió Otthon-nyitás nélkül mind a tíz témán balra/jobbra/felfelé
húz, 8 px-es lépésekkel és minden lépés között ismételt koordinátával.
A javítás előtti firmware UI-kódja már a beépített téma első húzásán elbukott.
A próba ellenőrzi a 15 ms utáni redraw-t, illetve 90 ms-os flush után az
esedékes rajzolás és inputolvasás folytatódását külön várakozás nélkül.
A valódi X utáni visszatérési és a 100 ciklusos memória-/objektumélettartam-
próba, valamint mindkét színformátum ASan-ellenőrzése megmarad.

Az adapter 0.6.4 pufferre váró flusha FreeRTOS taskértesítést használ.
Ezért a firmware nem hív `lv_refr_now`-t az UI runtime másik taskjából:
a saját LVGL-worker frissít, `LV_EVENT_REFR_READY` jelzi a kész képkockát.
Határidőn túli visszajelzésnél nincs képbetöltés; a következő kör a meglévő
loading oldallal próbálkozik. A kihagyott/helyreálló visszajelzés próbája
nulla idő előtti SD-képolvasást követel. Forrás: [adapter 0.6.4](https://github.com/espressif/esp-iot-solution/tree/5d75f3f0dc499d9ed4b69284a3741187c2b75a70/components/display/tools/esp_lvgl_adapter).

Az F12 eszközös visszajelzése sikertelen volt. Az F13 javulását és a tartós
CPU/FPS/DMA/PSRAM-adatokat újra fizikai panelen kell visszamérni; a host
ellenőrzés ezt nem helyettesíti.

## F14 – összevetés a mainnel, részleges rajzolás és két CPU-mag

A `main` (`04eef87`) és az F11 előtti `150fde5` részleges frissítést használt,
a normál animáció 16 ms-os volt. Az F11 `adfa395` ettől `TRIPLE_FULL` módra
tért át: minden animációs frame az egész 1280×800-as jelenetet újrarajzolta
és CPU-val elforgatta. Az F13 csak az időzítést állította vissza; a teljes
rajzolás költsége megmaradt. A felhasználó F13 után is kb. tízből egy húzást,
akadozást, 82% belső RAM-ot, 55% PSRAM-ot, 28–52% CPU0-t és kb. 1% CPU1-et
jelzett. Ezek visszajelzett pillanatértékek, nem saját műszeres mérés.

Az F14 a main részleges LVGL-rajzolásához tér vissza, a régi diff-pufferjavítás
helyett egyszerű CPU-tulajdonlással: az első flush előtt a legutóbb leadott
kész képből egyszeri `memcpy` készít alapot a szabad hátsó pufferbe. A CPU
csak a módosult részleteket forgatja rá; az utolsó flush után egyszeri C2M
write-back, majd teljes kész kép átadása következik. A kijelzett/leadott
forráspufferre nem írunk, nincs DMA-javítás vagy M2C invalidálás. Az 50 soros
PSRAM-részpuffer 80 000 bájt; új teljes képpuffer nincs. A PPA tiltott marad.
A patch csak az adapter buildbeli másolatát érinti, ismeretlen forrásnál leáll.

A GUI/touch adapterfeladat explicit CPU1-en fut, a Loxone worker CPU0-n.
A két mag megosztja az állapot mutexeit; nincs második LVGL-feladat vagy
párhuzamos LVGL-objektumkezelés. Az energiaadatok öt másodpercenként jutnak
az ingestbe; a Home és Slave-jelenlét a meglévő WS-deltát dolgozza fel,
nem nyit új kapcsolatot. Az [adapter útmutatója](https://docs.espressif.com/projects/esp-iot-solution/en/latest/display/tools/esp_lvgl_adapter.html)
és az [IDF feladatütemezési leírása](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32p4/api-reference/system/freertos_idf.html)
is támogat maghoz rendelt feladatokat. A magváltás önmagában nem csökkenti
a rajzolási munkát; azt a részleges frissítés csökkenti.

A korábbi desktop teszt DIRECT módja nem fedte le a firmware FULL módjának
költségét. Most az alap LVGL-próba a firmware-rel azonos 40 000 pixeles
részpufferrel fut. Azonos jelenetek és 30 animációs tick mellett külön FULL
összehasonlítás is készül; a flusholt pixelek száma mérhető, nem panel-FPS.
A buildelt adapter valódi CPU-forgatófüggvényével 480 puffer-újrahasználati
frame, átfedő/párnázott részletek, teljes jelenetcserék, RGB565/RGB888,
90°/270°, sikertelen submit és hiányzó szabad puffer vizsgálata fut.
A kész frame előtt nincs panelátadás; a régi puffer teljesen érintetlen.
A hiányzó alapmásolatot szándékosan visszaállító hibás változat elbukik.
A felhasználó az F14 (`b0a62d9`) után igazolta az akadásmentes animációt, a működő érintést és Loxone-oldalakat. Számszerű új CPU/FPS/inputkésés-mérést nem közölt.

Azonos RGB565 jelenet, 30 animációs tick, előzetesen befejezett belépési áttűnés:

| Téma | FULL mód flusholt pixelei | PARTIAL mód flusholt pixelei |
| --- | ---: | ---: |
| Rendszer | 30 720 000 | 3 633 786 |
| Élő otthon | 30 720 000 | 314 511 |
| Energiakör | 10 240 000 | 18 698 |
| Nap pálya | 30 720 000 | 171 850 |

A Nyugodt otthon statikus jelenete változatlan adatokkal egyik módban sem
kér új frame-et. A táblázat az LVGL által újrarajzolt/forgatásra leadott pixelt
számolja; a baseline 2 048 000 bájtos másolatát, cache-visszaírást, panelátadást
és hálózati munkát nem. Ez ezért nem azonos a teljes CPU- vagy memóriaforgalom
csökkenésével. A készüléken elért FPS/inputkésés továbbra is visszamérendő.

## Gyorsabb témaváltás – SD-olvasás és ismételt validálás

A balra/jobbra lapozás eddig minden váltáskor kétszer olvasta be a sablon
PNG-it: először a teljes validálás (az előnézetekkel együtt, CRC és teljes
zlib-kitömörítés), majd a betöltés. A `read_file()` `fread()`-et használt; a
FATFS `CONFIG_FATFS_VFS_FSTAT_BLKSIZE=0` beállításával a newlib 128 bájtos
stdio-puffere miatt minden 512 bájtos szektor külön SD-parancs volt, és az
igazítatlan PSRAM-cél miatt az SDMMC-meghajtó blokkonként, belső átmeneti
pufferen át olvasott (ESP-IDF 5.5.4 `sdmmc_read_sectors`).

A javítás a működést és a megjelenített képpontokat nem változtatja:

- A `read_file()` POSIX `open`/`fstat`/`read` hívással, 128 bájtra igazított
  PSRAM-pufferbe olvas. A FATFS így klaszterenként egy több blokkos DMA-
  átvitelt kér. Foglalási hibánál a korábbi `malloc()` puffer marad.
- A boot és minden telepítés/törlés utáni `scan()` a teljesen validált
  sablonkönyvtárak ujjlenyomatát (név, méret, módosítási idő) megjegyzi.
  Változatlan könyvtárnál a lapozás a `template.json` teljes sémaellenőrzését
  futtatja, a betöltött PNG-ket pedig egyszer olvassa be, chunk-CRC-vel
  ellenőrizve, ismételt kitömörítés nélkül. Bármilyen eltérésnél (új, törölt,
  cserélt fájl, SD-csere) a korábbi teljes ellenőrzés fut; hibánál a
  Rendszer nézet marad, mint eddig.
- A `selection.txt` mentése a téma betöltése utáni, változatlan generációjú
  `app_templates_load_pending()` hívásra kerül (kb. 200 ms-mal később), így a
  FAT-metaadatírások nem késleltetik a lapozást. Sikertelen írást a következő
  kör újrapróbál.
- Az elfogadott gesztus bináris szemaforral azonnal felébreszti a runtime
  taskot, nem kell kivárni a ciklus végi 200 ms-ot.

Két további, a felületet lassító felesleges ellenőrzés is kikerült:

- Az Otthon-oldalak betöltése (`app_templates_home_load_for`) minden
  oldalváltáskor teljesen kitömörítette a háttér- és ikon-PNG-ket egy
  ideiglenes pufferbe, majd a `home_decode_images()` az LVGL lodepng-
  dekóderével még egyszer. A csomagot a `scan()` már teljesen ellenőrizte, a
  lodepng a chunk-CRC-t és az Adler-32-t is vizsgálja, és dekódolási hibánál
  ugyanaz a betöltőképes újrapróbálás fut (ezt a preview sérült háttér/ikon
  tesztje lefedi). A betöltés ezért csak a PNG-szerkezetet és a méretet nézi.
- A runtime task 200 ms-onként, zárt diagnosztikai nézet mellett is lekérte a
  teljes diagnosztikai pillanatképet: heap-statisztikát (a legnagyobb szabad
  DMA-blokk a heap bejárásával) és a Wi-Fi RSSI-t, ami az `esp_hosted` miatt
  SDIO-s RPC a C6 felé. Most csak a megnyitott nézet kéri le, változatlan
  tartalommal. A CPU-terhelés első értéke megnyitás után legfeljebb 2 s-ig a
  legutóbbi mintavétel óta eltelt idő átlaga.

Az Otthon-kártyák közötti lapozás eddig minden lapnál újra beolvasta és
dekódolta a háttérképet (kb. 0,9–1,1 MB PNG, 1280×800-as ARGB8888 dekódolás és
RGB565-átalakítás) és a logót, pedig a háttér csak a módtól (kártyák vagy
fogyasztók), a napszaktól és az erőforráscsomag generációjától függ. Ha ezek
változatlanok, a dekódolt háttér- és logópuffer megmarad, és az új
`app_templates_home_load_icons()` csak az adott lap ikonjait olvassa be. A
betöltőkép és a megjelenített képpontok változatlanok. Bármilyen hibánál
(sérült ikon, foglalt SD, közben cserélt csomag) a teljes oldal felszabadul, és
a következő próbálkozás a hátteret is teljesen újratölti.

A `tests/preview` `ZOLEE_THEME_SWITCH_BENCH=1` módja a valódi UI-kódon méri
a betöltőkép, az előkészítés, a nézetépítés, az első kép és az áttűnés idejét,
és a végső kép ellenőrzőösszegét is kiírja. Hoston (RGB565, 33 váltás) az
előkészítés ideje kb. 580 ms-ról 57 ms-ra csökkent; mind a 11 téma végső
képe és a preview mind a 143 mentett képe bájtra azonos (a később
hozzáadott, csak változáskor rajzoló frissítésnél lásd a lenti összevetési
módszert). A host lemezcache
miatt ez az SD-olvasás javulását nem tartalmazza; a sablononként beolvasott
adat kb. 48 MB-ról 22 MB-ra (a tíz gyári témán összesen), a szektoronkénti
parancsok helyett klaszterenkénti átvitelre változik. A készüléken elért
váltási időt fizikai panelen kell visszamérni.

## Csak változáskor rajzoló frissítés – Master és 4B Slave

Az LVGL 9.5-ben az `lv_label_set_text()`, az `lv_image_set_src()` és az
`lv_obj_set_style_*()` színbeállítók azonos értéknél is érvénytelenítik az
objektumot. A pozíció-, méret-, flag-, állapot- és `lv_bar_set_value()` beállítók
már maguk kihagyják a változatlan értéket. Periodikus frissítésben ezért minden
szöveget, képforrást és színt a `*_if_changed` segédekkel vagy az
`lv_image_get_src()` összevetésével kell írni.

- **4B Slave (`firmware/slave-waveshare-4b/ui`)**: a 33 ms-os `refresh`
  változatlan adat mellett is kb. 40 területet érvénytelenített képkockánként
  (négy érték-, akku-, hőmérséklet-, szél-, óra-, üzenet- és diagnosztikai felirat
  kétszeres, árnyékolt rajzolással, az időjárásikon, a gyűrűk, utak és pontok
  színe). Most nulla; a mozgó energiapontok és a valódi változások ugyanúgy
  frissülnek. A kaputelefon-fedőréteg (állapot, gombfeliratok, gombszín) a
  hívás alatt sem rajzol újra feleslegesen, így nem versenyez a videókép
  frissítésével.
- **Master sablonok**: a 200 ms-os `template_update` a nap/hold korong
  árnyékszínét, a műszerek (03) ívszínét és a beépített időjárásikont is csak
  változáskor írja.

Ellenőrzés: a 4B szimulátor 30, a Slave kaputelefon-preview 10 üresjárati
frissítésen át számolja az `LV_EVENT_INVALIDATE_AREA` eseményeket (elvárt: 0).
A régi kód mindkét teszten megbukik.

- **Master, 2026-10-29**: a 09 Nap pálya naphalója (keret- és árnyékstílus) és a
  beépített Rendszer nézet energiaút-vonalainak színe, valamint a hálózati és
  állapotikon képe is csak változáskor íródik. Előtte változatlan adatnál a 09
  körönként 8, a Rendszer nézet 12 területet érvénytelenített, és az animáció
  minden képkockán a teljes vonal-befoglalókat újrarajzolta (Rendszer nézet: 30
  tick alatt 3,55 helyett 0,02 teljes képkocka; 09: 0,17 helyett 0,02).

Master-ellenőrzés: a `tests/preview/preview.c` `test_idle_redraw_all` a
renderköltség-futásban (`ZOLEE_RENDER_COST_ONLY=1`) minden telepített témát
nappal és éjjel, valamint a Loxone fogyasztói és összes Otthon-kártyalapját a
valódi 200 ms-os körrel (`render_runtime`, asszisztens, postaláda) 10 körön át
méri; elvárt 0 érvénytelenítés. Hibakereséshez `IDLE_REPORT=1` kiírja az
érvénytelenített területeket és objektumokat.

**Képpont-összevetés részleges frissítésnél.** Az LVGL szoftveres renderelője a
részletekben rajzolt átméretezett képeknél és élsimított íveknél 1–2 (ritkán
több) egységnyi eltérést adhat a teljes újrarajzoláshoz képest; ez a régi kódban
is megvolt. Ha egy változtatás csökkenti a felesleges érvénytelenítést, a mentett
képek ezért néhány képpontban eltérhetnek, holott az UI-állapot azonos. Ilyenkor
a mentés előtt teljes újrarajzolással (`lv_obj_invalidate(lv_screen_active())`,
`lv_refr_now()`) kell összevetni: a 143 Master- és 9 Slave-kép így bájtra
azonos volt a változtatás előtt és után. A részleges és a teljes rajzolás
közötti eltérés az érintett képeken csökkent.

## Felhasználói élmény bővítések – terhelési szerződés

A `feature/ux-improvements` funkciói a meglévő teljesítményszabályokat követik:

- **Akku hátralévő idő:** mintánként egy exponenciális simítás (néhány
  lebegőpontos művelet), memória- és SD-hozzáférés nélkül; a felirat csak
  változáskor íródik.
- **Postaláda-jelvény:** egyetlen, natív méretű (52×52) beágyazott PNG, egyszer
  dekódolva; a 200 ms-os kör csak a láthatóságot/helyet írja változáskor.
- **Jelenlétvezérlés:** a közös, allokációmentes fényerő-állapotgép; a Loxone
  jeleket egy kis, zár alatti pillanatkép adja (nincs új kapcsolat vagy kérés).
- **4B Mai összesítő:** a 45 KiB-os statisztika-pillanatkép PSRAM-ban, csak
  látható nézetnél, legfeljebb másodpercenként; üresjáratban 0 érvénytelenítés
  (szimulátorteszt).
- **Belső beállítás-tartalék:** csak tartalomváltozáskor ír flash-t, alacsony
  prioritású feladatban, 15 s-os összevonással; a témaváltás nem indít írást.
- **GitHub-témafrissítés:** csak kérésre, saját feladatban; a nagy PNG-k PSRAM-ba
  töltődnek, az SD-zár csak a rövid írások idejére foglalt.
- **Webfelület:** a közös stíluslap oldalanként beágyazva (nincs plusz HTTP-kérés),
  a firmware-ben kb. 3,5 KiB oldalanként.

## Belső RAM: feladatvermek méretezése (2026-10-28)

Az eszközön mérve a belső heap 234 KiB-ot tartott foglalva, és a **DMA-képes**
szabad memória 1967 B-ra, a legnagyobb DMA-blokk 1088 B-ra csökkent. Ettől
bukott el az SD olvasása (`sdmmc_read_sectors: not enough mem`), a TLS-kontextus
létrehozása (OTA és témafrissítés), és ezért lassult a témaváltás 30-49 s-ra.
A feladatvermek mindig belső RAM-ból foglalódnak, ezért a `/api/diagnostics/tasks`
jelentés alapján a túlméretezett vermeket a mért csúcshoz igazítottuk:

| Feladat | Mért csúcs | Régi | Új |
| --- | --- | --- | --- |
| `ui_runtime` | 6212 B | 16384 | 12288 |
| `main` (ESP-IDF) | 5064 B | 12288 | 10240 |
| `sd_recovery` | 576 B | 4096 | 3072 |
| `time_sync_task` | 320 B | 4096 | 3072 |
| `wifi_reconnect` | 292 B | 4096 | 3072 |
| `template_raw` | 2288 B | 8192 | 6144 |
| `auto_ota` | 296 B üresjáratban | 8192 állandó | napváltáskor indul |

**A mért csúcs csak az addig bejárt utakat fedi le.** A `stats` feladatnál ez
félrevezetett: a másodperces tick 1720 B-ot használ, a napi mentés viszont
cJSON-nal és lebegőpontos formázással dolgozik, és a 4096 bájtos verem
túlcsordult (`Stack protection fault`, task `stats`). Ezért a JSON-t,
lebegőpontos formázást vagy harmadik féltől származó, ritkán járt ágat futtató
feladatok megtartották az eredeti méretüket: `stats` 6144, `backup_sync` 6144,
NimBLE host 8192, `presence_nvs` 4096, `websocket_task` 5120, `mdns` 3328.

Az `auto_ota` korábban állandóan élt, és napi egy ellenőrzésért kötött le
8 KiB-ot; most a napváltás indítja, és lefutás után megszűnik. Együtt kb.
26 KiB belső RAM szabadul fel.

Nem csökkentettük a `httpd` (12288, mért csúcs 9884 B) és a `loxone` (12288,
mért csúcs 8308 B) vermét: ezeknél a tartalék már most is szűk. Az LVGL
adapter 32 KiB-os verme PSRAM-ban van.

Új méretezés előtt mindig a `/api/diagnostics/tasks` mért értékeiből indulj ki.

A mért csúcs csak az addig bejárt utakat fedi le, ezért a firmware percenként
megnézi az összes feladat legkisebb veremmaradékát, és feladatonként egyszer
figyelmeztet (`Kevés a verem: <feladat>, <n> B szabad`), ha 768 bájt alá esik.
Így egy ritkán járt, mélyebb hívási lánc időben kiderül, nem pedig névtelen
pánikkal. A ténylegesen szűk tartalékú feladatoknál (`backup_sync`, NimBLE
host, `stats`, `websocket_task`, `mdns`) ezért vissza is emeltük a méretet.

### A DMA-képes keret külön szűk

A veremcsökkentés után a szabad belső RAM 18 439 B-ról 41 863 B-ra nőtt, és a
témaváltás 29 992 ms-ról 9803 ms-ra (09-solar-journey), illetve 2357-3014 ms-ra
(10-battery-diagnostics, 01-live-home, 06-energy-orbit) gyorsult. A **DMA-képes**
szabad memória viszont 1967 B-ról csak 2855 B-ra változott: a felszabadult
vermek nem abból a régióból foglaltak. Az SD-olvasás és a kriptográfiai
gyorsító kizárólag DMA-képes belső RAM-ot tud használni, ezért az OTA és a
témafrissítés TLS-hibája megmaradt.

A régiónkénti bontás a soros konzolra kerül a `/api/diagnostics/tasks`
lekérésekor (`heap_caps_print_heap_info`), a JPEG-dekóder indulási DMA-foglalása
és a rendszerindítás végén a szabad DMA-memória pedig az eseménynaplóba.
Méréssel kell eldönteni, melyik fogyasztót érdemes visszavenni.

### Mit terhel még a DMA-keret

A webes felület legfeljebb négy egyidejű kapcsolatot tart (`max_open_sockets`,
LRU bontással), mert minden kapcsolat lwIP-puffereket köt le a DMA-képes belső
RAM-ból. A sablonfájlok olvasása egyetlen, induláskor foglalt 8 KiB-os belső
DMA-pufferen keresztül megy: az SD-vezérlő DMA-ja a PSRAM-ot nem éri el, így
enélkül minden olvasás futásidőben foglalna átmeneti belső puffert.

A betöltőkép megjelenésére a futtató feladat zár nélkül vár (illékony
jelzőbit), mert a korábbi 20 ms-os zárpróbálkozások váltásonként több
`Failed to acquire LVGL lock` adapter-hibasort írtak a naplóba.

### Rövid Loxone adatkimaradás – UI befagyasztása

A korábban érvényes energiamintával kirajzolt normál témát és Loxone
Otthon-oldalt a firmware legfeljebb **10 másodpercig változatlanul tartja**,
ha az adatkapcsolat vagy az érvényes energiaminta kimarad. Az
`app_loxone_display_grace.h` külön UI-policy-ja az eredeti runtime-ciklusban,
statikus néhány bájtos állapottal fut; nincs új heap-foglalás, képmentés,
külön task vagy SD-hozzáférés. A korábbi LVGL-objektumokat megtartjuk,
az animáció, téma-újraolvasás és Otthon-értékfrissítés szünetel. Így
rövid szakadásoknál elmarad a teljes képernyős hibaoldal és a
visszatérő teljes témadekódolás. A kaputelefon és az OTA ezt továbbra is
felülbírálja.

A Loxone worker ettől függetlenül megszakítja az adatfolyam statisztikai
folytonosságát, és újracsatlakozik; a régi képernyőadatok sem
telemetriának, sem vezérlési visszajelzésnek nem használhatók.
A touch-események a rövid türelmi időn belül nem indítanak
Otthon-vezérlést vagy témalapozást. A 10 másodperc után elérhető
hibaképernyő és a beépített helyreállítás a korábbi módon működik.
A hardveres PSRAM-/CPU-terhelési hatást a valós kijelzőn kell mérni.
[Részletek](loxone-direct.md#kapcsolat-és-hibák).

### Kijelző háttérműveletek alatt

OTA, csomagtelepítés és GitHubos frissítés alatt a kijelző statikus
„Háttérfeladat miatt foglalt..." üzenetre vált (`app_ota_operation_active()`).
Ilyenkor nincs témabetöltés, animáció és SD-olvasás, így a mag, az SD és a
hálózat a művelet rendelkezésére áll; a kaputelefon csengetése továbbra is
elsőbbséget élvez. A művelet végén a megszokott nézet magától felépül.
Memóriát ez nem szabadít fel (a kijelző pufferei PSRAM-ban vannak), a CPU- és
SD-versengést viszont megszünteti.

### Második kör: a DMA-keret tágítása (2026-10-28)

A régiós bontás szerint a 217 KiB DMA-képes belső RAM-ból ~210 KiB foglalt, és
ebből a feladatvermek teszik ki a java részt. A `/api/diagnostics/tasks` mért
csúcsai alapján tovább szűkítettük azokat, amelyeknél bőven volt tartalék, és
csökkentettük a kapcsolatonkénti TCP-puffereket:

| Tétel | Mért használat | Régi | Új |
| --- | --- | --- | --- |
| `ui_runtime` | 6196 B | 12288 | 10240 |
| `websocket_task` (Loxone) | 1848 B | 6144 | 4096 |
| `ble_seed` (NimBLE host) | 3188 B | 8192 | 5120 |
| `backup_sync` | 3832 B | 6144 | 5120 |
| `mdns` | ~1000 B | 4096 | 2816 |
| SD olvasási DMA-puffer | — | 8192 | 4096 |
| `LWIP_TCP_SND_BUF`/`WND` | — | 5744 | 2880 |

A TLS kriptográfiai gyorsítója DMA-képes belső RAM-ot igényel: amikor abból
672 B a legnagyobb szabad blokk, a `mbedtls_ctr_drbg_seed` általános hibával
elbukik (`TLS=0x8011`, `mbedTLS=1`), és a kapcsolat létre sem jön. A mérés
szerint az első HTTPS-kapcsolat (api.github.com) még sikerült, a következő
(github.com, SHA256SUMS.txt) már nem – tehát nem a kiszolgálóval van baj.

### Feladatvermek az RTC-területen

A veremméret és a DMA-keret ellentmondását nem lehet méretezéssel feloldani:
a nagyobb verem biztonságos, de elveszi a DMA-képes memóriát, a kisebb pedig
túlcsordul. A megoldás az, hogy a hosszú életű, DMA-t nem igénylő feladatok
verme a teljesen kihasználatlan RTC-területre kerül (`app_task_mem.h`,
`MALLOC_CAP_RTCRAM`): `stats`, `backup_sync`, `presence_nvs`,
`time_sync_task`, `wifi_reconnect`, összesen ~22 KiB. Az RTC memória nincs a
gyorsítótár mögött, ezért flash-írás (NVS) közben is használható – ez a PSRAM
verem esetében nem lenne igaz. Megszűnő feladathoz nem való, mert
`vTaskDeleteWithCaps` kellene hozzá.

### Audio indítási memóriahiba – meglévő vermek újrahasználata (2026-11-14)

A panel `worker-start; phase=0; text=0; binary=0; JSON=0` naplója mellett
a belső memória szabad mérete **20795 B**, a legnagyobb szabad blokk viszont
csak **7936 B** volt. A DMA-képes részben **10995 B** maradt szabad. A külön
Audio-controller 8192 B-os veremkérése már az egybefüggő blokk méretén
elbukott; az összes szabad bájt összege erre nem elegendő bizonyíték.

Az Audio-controller ezért a már fenntartott **10240 B-os Master `main`**
vermén fut a boot befejezése után. A `noinline app_boot()` visszatér,
így helyi pufferei nem növelik a natív hitelesítés hívási láncát.
A borítómunka a szintén már fenntartott **8192 B-os `ota_check`** feladathoz
került: egy callback egy képet kezel, a firmware-műveletek elsőbbségével.
A Miniserver hangerőparancsai és az UI saját feladaton maradnak.

Ezzel két további 8192 B-os verem létrehozásának igénye megszűnik; meglévő
vermet nem csökkentünk. A natív WebSocket saját 4096 B-os verme, a mindig
belső RAM-ból foglalt TCB és a TLS/lwIP átmeneti pufferei továbbra is
szükségesek. A változás fizikai szabadmemória-nyeresége még nem mért adat:
a hibás firmware-ben már az első Audio-feladat sem tudott elindulni.

A Master és a 4B build a tényleges `.su` fordítói adatokból vizsgálja az
érintett saját függvények veremkeretét. A boot/main szétválasztás és az
OTA-worker kis kerete külön kaput kap; a könyvtári hívási lánc legmélyebb
pontját a paneles `/api/diagnostics/tasks` méréssel is ellenőrizni kell.
[Az Audio feladatkiosztása, tesztjei és fizikai elfogadása](audio-controller.md#memória-és-életciklus).

## A 09-es téma holdrajza

A holdszámítás a megjelenítő feladatban, az LVGL-záron kívül fut percenként. A ritkább eseménykeresés eredménye megmarad. Nincs új feladat vagy hálózati végpont. A 48×48-as ARGB puffer 9216 bájt PSRAM, a megnyitott ablak 88×88-as korongja további 30 976 bájt. Ezek a képpontok költségei, az LVGL-objektumok és a verem külön mérendők. Az ablak bezárásakor a nagy kép, képernyőváltáskor mindkét kép és gyorsítótár-bejegyzés felszabadul.

Panelpróbán ellenőrizd a belső RAM, DMA, PSRAM, legnagyobb blokk és a megjelenítő veremtartalékát ismételt megnyitás, témaváltás, BLE, kaputelefon-hívás és OTA előtt és után.
