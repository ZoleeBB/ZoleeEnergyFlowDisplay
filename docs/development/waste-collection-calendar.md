# Hulladéknaptár / Waste collection calendar

A VERTIKAL funkció a Master kijelző saját internetkapcsolatával működik, Home Assistant
és egyéb közvetítő nélkül. Az Egyéni naptár teljesen helyi szerkesztésű,
a szolgáltatói adatokhoz internet nem szükséges. Alapértelmezetten ki van kapcsolva. A 10,1″-es és a
4B Slave hitelesített Bluetooth-kapcsolaton kapja a Master naptáradatait.

## Beállítás és használat

1. A Master helyi webfelületén nyisd meg a **Hulladéknaptár** (`/waste`) fület.
2. Válaszd a VERTIKAL szolgáltatót, és a **Naptár frissítése** gombbal
   töltsd le a helylistát. Ehhez internet és működő SD-kártya szükséges.
3. Válaszd ki a települést, az utcát és – ha ugyanaz az utca több körzethez
   tartozik – a körzetet. Településszintű naptár esetén nincs utca.
4. Kapcsold be a funkciót, állítsd be a szállítás napjának határidejét
   (alapesetben **08:00**) és a Master megjelenítését, majd mentsd.
   A központi beállítás módosítása a meglévő mentési/újraindítási szabályt követi.
5. Ugyanezen a fülön a párosított Slave-ek külön kapcsolhatók. Ez a Master
   tartós Slave-profiljában tárolódik; az eszközök alapértelmezésben láthatják
   a hulladéknaptárat, ha a központi funkció engedélyezett.

A fejléc alatti statikus sorban a kukásautó és az érintett hulladéktípusok
a szállítást megelőző napon jelennek meg, és a szállítás napján a beállított
időpontig láthatók. Ha a következő napra is van szállítás, annak típusai
továbbra is láthatók. A többi napon csak kisebb, 35%-os átlátszóságú
kukásautó jelenik meg. Borostyánszínű pont jelzi a hiányos vagy elavult adatot.

Az ikon érintése megnyitja a Nap/Hold ablakkal azonos elvű, görgethető
részleteket: helyszín, utolsó ellenőrzés, hulladéktípusonként a következő
ismert szállítás, valamint a mai naptól számított 30 nap ismert eseményei.
A hiányos adatok nem számítanak üres napnak. Az ablak X-szel vagy a
háttér érintésével bezárható; 30 másodperc tétlenség után automatikusan zár.

## Egyéni naptár

1. A szolgáltató mezőben válaszd az **Egyéni** opciót. Nem kell települést,
   utcát vagy körzetet megadni. A VERTIKAL korábban mentett helye megmarad,
   ezért később vissza lehet váltani.
2. Pipáld be azokat a hulladéktípusokat, amelyeket a saját szolgáltatód kezel.
   A nyolc választható típus: kommunális, általános szelektív, kerti
   zöldhulladék, fenyőfa, papír, műanyag és fém, üveg, konyhai biohulladék.
   Legalább egy típus szükséges. Kikapcsoláskor a korábbi bejegyzések
   nem törlődnek; újbóli bekapcsoláskor ismét megjelennek.
3. Válassz az eszköz helyi órája szerinti tárgyév és a következő év között.
   Mindegyik nézetben mind a tizenkét hónap látható, hétfővel kezdődő hetekkel.
   Kattints a napra: a párbeszédablak mutatja a már rögzített eseményeket.
   Egy művelettel egy hulladéktípust lehet hozzáadni.
4. Ismétlés: egyszeri, heti, kétheti, háromheti, havonta azonos dátumon.
   A heti ciklusok ugyanarra a hétköznapra esnek (7/14/21 nap);
   a havi ismétlés a hónap ugyanolyan sorszámú napján történik.
   Ha egy hónapban ez a nap nem létezik (pl. február 31.), az kimarad.
   A kiválasztott nap az első, az ismétlés legkésőbb december 31-ig tart.
   Többszörös felvétel esetén a kijelzőn egy típus csak egyszer jelenik meg.
5. Törléskor válaszd a csak ezt az eseményt vagy a négy ciklikus opció egyikét.
   Kizárólag az adott hulladéktípus, a kiválasztott nappal kezdődő,
   év végéig terjedő megfelelő dátumok törlődnek.
6. A következő év nézetében az **Előző évi ismétlések másolása** gomb
   megerősítés után hozzáadja az előző év aktív ismétlési szabályait,
   a már rögzített következő évi események törlése nélkül. A heti ciklus
   fázisa az évhatáron folytatódik, a havi dátum változatlan. Az egyszeri
   események és az egyedi törlési kivételek nem öröklődnek. A ciklikus
   törléssel megszüntetett, már hátralevő esemény nélküli szabály nem indul újra.
7. A **Naptár mentése** gomb egyetlen művelettel menti mindkét év és
   a kezelt típusok módosításait. A kiválasztott, üres év tudatosan
   menthető. A még nem mentett év ismeretlen, nem garantáltan szállításmentes.
   Mentés nélkül kilépéskor figyelmeztet a böngésző; a módosítások újraolvasással
   elvethetők. Másik kliens időközbeni mentése esetén a revízióellenőrzés
   nem engedi felülírni a frissebb naptárat.
8. Kapcsold be a funkciót, állítsd be a kijelzőket és a szállítási határidőt,
   majd a **Beállítások mentése** gombbal mentsd a szolgáltatóválasztást.
   Ez a művelet a meglévő beállítási eljárás szerint újraindítást kérhet.

Az Egyéni naptárnál nincs napi internetes lekérés, ETag vagy hétnapos
elavulási figyelmeztetés. Az esetleg még nem megadott következő év miatti
lefedettségi figyelmeztetés azonban megmarad. A részletes ablak csak a
bejelölt típusokat mutatja, az utolsó internetes ellenőrzés helyén az
Egyéni naptár megjelölése szerepel. Évváltáskor az előre eltárolt következő
év automatikusan a tárgyév lesz; az új következő év üres szerkesztési lapot kap.
Új év mentésekor a korábbi, már nem szerkeszthető év helye felszabadul.

## Adatforrás, frissítés és hibakezelés (VERTIKAL)

A [tamasmarton/ha-hulladeknaptar](https://github.com/tamasmarton/ha-hulladeknaptar)
(MIT) projekt dokumentálja a VERTIKAL Group által közzétett formátumot:

`https://ugyfelszolgalat-vertikalgroup.hu/media/hulladeknaptar/data-{year}.json`

A firmware saját C-olvasót használ. A szolgáltató adatait nem másoljuk a
repóba; ezek a szolgáltató által közzétett címről származnak. A fájl `towns`
mezője településeket, egyszerű körzethivatkozásokat vagy utca→körzetlistát,
a `sch` mező a négy típus `v`, `s`, `z`, `f` MMDD napjait tartalmazza.
Az évenként változó körzetindex helyett a hely szöveges neve mentődik.

- HTTPS, hitelesítési lánc ellenőrzése, feltételes GET (ETag/Last-Modified)
  és 1 MiB felső mérethatár. Az OTA meglévő háttérworkerét használja,
  így Loxone módban a main taskot foglaló Audio-kapcsolattól is független.
- Induláskor cache-beolvasás és ellenőrzés; utána napi 03:00-kor,
  sikertelenség esetén háromóránként újrapróbálkozás. Decemberben a következő
  év letöltését is megkísérli; a még nem publikált következő év 404-es
  válasza nem töröl mentett adatot. A szolgáltató publikációjától függ a
  naptári lefedettség.
- A letöltés SD staging fájlba, 2 KiB-os I/O-blokkokban történik. A parser
  1 KiB-os olvasópufferrel dolgozik, teljes JSON-fa nélkül; mélységkorlát 16,
  egy helyhez tartozó körzetkorlát 16. OTA/sablonfrissítés elsőbbséget kap.
- Az SD-n két év, évparitás szerint: `waste-0/1.json`, `waste-0/1.meta`,
  `waste-0/1.cache`. A kivonat verziózott és CRC32-ellenőrzött,
  a szolgáltatóhoz és pontos címhez kötött (legfeljebb 1002 bájt/év).
  A fájlcsere staging/backup megoldással történik.
- Internetkimaradáskor a korábban ellenőrzött naptár érvényes; 7 nap után
  figyelmeztetés jelenik meg. Ha nincs ismert naptár, a kijelző ezt jelzi,
  nem talál ki szállítási napokat.
- A központi `waste` konfiguráció a `config.json` részeként menthető; a
  szolgáltatói naptár/cache nem része a konfigurációs mentésnek.
  A Slave láthatósága a meglévő, NVS-ben tárolt párosított profil része.
  Gyári visszaállításkor a hulladékfájlok is törlődnek.

## Megjelenítőréteg és saját témák

A központi, jóváhagyott kilenc piktogram a firmware-ben egyszer szerepel:
aktív kukásautó 56×36, inaktív változat 36×24, nyolc hulladéktípus 32×36 pixel.
A meglévő hat natív LVGL RGB565A8 tömb 22 464 bájt; a négy további
(papír, műanyag és fém, üveg, konyhai biohulladék) összesen **13 824 bájt**.
Az új ikonok importálásához a generátornak a `--extended` kapcsolót kell átadni.
Az eredeti öt piktogram változatlan. A VERTIKAL továbbra is csak a négy
eddigi hulladéktípust használja.
Az eredeti nagy látványterv nincs a repóban; az importáló
`tools/prepare_waste_icons.py` csak jóváhagyott RGBA-forrással futtatandó.
A központi alapikonokhoz nincs PNG-dekódolás és SD-olvasás.

Az összes gyári energiatémához és a beépített Rendszer témához van közös
megjelenítőréteg. A gyári nézeteken a teljes, 208×38 pixeles, legfeljebb
kilenc ikont befogadó sor témánként külön ellenőrzött helyet kap, így az alcím is olvasható marad.
Öt vagy több egyidejű hulladéktípusnál a teljes sor arányosan zsugorodik,
hogy ugyanabba a 208×38-as területbe férjen. További képelemek csak akkor
jönnek létre, ha ténylegesen szükség van rájuk.
A Nap pálya témán a jelzés közvetlenül a „Tiszta energia. Zöldebb holnap.”
felirat alá kerül, a rendkívüli hálózati állapot buborékja alább jelenik meg.
A beépített Rendszer fejlécében a programnév egy sorba kerül, hogy alatta a
jelzés, a projektcím, az időjárás és a postaláda egyidejűleg is elférjen.
Új egyéni témán az alaphelyzet x=32, y=60. A témacsomag szerkesztésekor a `template.json`
`light` és/vagy `dark` jelenetében opcionális:

```json
"waste_calendar": {
  "x": 32,
  "y": 60,
  "replace_label": "Energy Flow Monitor",
  "icons": {
    "truck": "my-truck.png",
    "recycling": "my-yellow-bin.png"
  }
}
```

A `replace_label` opcionális, pontos szövegegyezéssel a dekoratív feliratot
cseréli le. Ikonkulcsok: `truck`, `inactive`, `mixed`, `recycling`,
`green`, `tree`, `paper`, `plastic_metal`, `glass`, `bio`. Bármelyik kihagyható: a központi alapértelmezés marad;
ha csak a kukásautót cserélik, annak kicsinyített változata lesz inaktív.
A fájlok a téma ZIP-jében legyenek. A meglévő 32 képes/nyers változatos
korlát továbbra is érvényes; az ikonokhoz a meglévő nyers RGB565A8
segédfájl-kezelés készíti elő a használt méretet, ha van kapacitás.
A webes sablonkezelő ellenőrzi a manifestet és a hivatkozott fájlokat.
A Rendszer és a 4B saját UI-ja a központi képeket használja. A 10,1″-es
Master és Slave továbbra is kattintható jelzést és részletes ablakot kap.
A részletes ablak jobb alsó részében a jóváhagyott, átlátszó hátterű
kukásautós illusztráció látható nappal és éjjel. A natív 330×220 pixeles
RGB565A8 kép 217 800 bájtot foglal a firmware flashében; nincs PNG-dekódolás,
SD-olvasás vagy külön kibontott képpuffer. A teljes forráskép nincs a
repóban; az importáló `tools/prepare_waste_popup.py`, a végleges nyers
asset `main/assets/raw/waste_popup.rgb565a8`. A kép csak a megnyitott
popupban jön létre; a bal oldali eseménylista szükség esetén tördelhető
és görgethető. A hosszú cím és a figyelmeztetés nem takarja a képet.
A 4B firmware és szimulátor nem tartalmazza ezt a képadatot.
A 720×720-as 4B Slave csak akkor jeleníti meg a kukásautót és az érintett
típusokat, amikor a Master szerint aktív a szállítási időablak (előző nap
éjféltől a szállítás napján beállított időpontig). Nincs inaktív ikon vagy
részletes ablak; az adott Slave láthatósági kapcsolója továbbra is érvényes.

## Az egyéni naptár tárolása

A két év egy külön, rögzített 3830 bájtos, CRC32- és revízióvédett
`waste-manual.cache` fájlban tárolódik az SD-n. A natív, öt ismétlési
sík és az aktív ismétlési fázisok megőrzik a többszörös rögzítéseket,
a kikapcsolt típusokat és a másoláshoz szükséges eredeti szabályokat.
A tényleges megjelenítéshez csak a meglévő két éves napi maszk szükséges;
a szerkesztési adatot átmenetileg olvassuk be. Új állandó feladat vagy
permanens szerkesztőpuffer nincs. Sikeres mentéskor az aktív Egyéni
naptár azonnal frissül. Az SD-fájl atomi staging/backup cserét használ,
hibás vagy csonka fájl nem írható felül automatikusan.

A hitelesített helyi `/api/waste/manual` GET/POST fix bináris keretet
használ; a böngésző végzi a naptári szerkesztést, nincs nagy JSON-fa.
A webes ikonokhoz a `/api/waste/icons` a már beágyazott natív képsíkokat
küldi, így nincs második PNG-készlet a flashben. A konfigurációmentés
továbbra is a beállításokat menti; az egyéni program külön SD-fájl,
amelyet külön is érdemes biztonsági másolatként megőrizni.
A szolgáltatóváltás nem törli a másik mód mentett naptárát.
Gyári visszaállításkor az egyéni naptár és a staging/backup fájljai is törlődnek.

## Műszaki modulok és ellenőrzés

- `app_waste_provider.h/.c`, `app_waste_vertikal.c`: bővíthető szolgáltatói
  interfész, streamelt lista és hely szerinti kivonat.
- `app_waste_calendar.c`: két, évenként 374 bájtos naptárszerkezetből
  kiszámított állapot, DST-független helyi naptári napokkal. Az egybájtos napi
  maszk nyolc típust kezel; az opcionális első/utolsó nap megkülönbözteti a
  gördülő naptár nem ismert napjait az üres napoktól.
- `app_waste_cache.c`, `app_waste_runtime.c`: cache, frissítési ütemezés,
  a tényleges hálózati és SD-műveletek. A kiterjesztett, v2 cache
  megőrzi a támogatott típusokat és a pontos lefedettséget. A teljes éves,
  négytípusos VERTIKAL a korábbi v1 formátumot olvassa és írja.
- `app_waste_display.c`: 392 bájtos verziózott/CRC-s hitelesített GATT
  állapot, csak a kiválasztott hely és a tömör megjelenítési adatok.
  A VERTIKAL v1 üzenete változatlan méretű és formátumú. A kibővített
  típusokhoz v2 szükséges mindkét oldalon; a nyolc dátum tömörítve fér el
  ugyanabban a 392 bájtos keretben, a három teljes UTF-8 mező is megmarad.
  Régi Slave a v2 keretet nem értelmezi, ezért az ilyen forráshoz Slave-frissítés kell.
  A Slave 30 s-onként ellenőrzi; nincs szolgáltatói internetkapcsolata.
  Kapcsolatvesztéskor a pillanatkép törlődik; a Master offline cache-e ettől
  függetlenül megmarad. A 4B-n a kaputelefon elsőbbsége megmarad, de a
  rövid jelenlét/OTA és hulladéknaptár-olvasás nem vár egy teljes lapozott
  statisztikaátvitel végére: a szabad ATT-továbbítási ablakban sorra kerül.
- `app_waste_ui.c`, `app_waste_assets.c`: közös statikus megjelenítés,
  csak bekapcsolt funkciónál aktív widgetek; részletes ablak csak érintésre.
- `app_waste_manual.c`, `assets/web/waste-manual-model.js`: a helyi naptár
  fix kerete, ismétlések és kétnyelvű szerkesztőmodell.
- `app_waste_web.inc`, `assets/web/waste.js`: hitelesített webes
  konfiguráció, helylista streamelése és Slave-profil revízióellenőrzése.
- A szolgáltatói olvasót 2027-es élő fájllal is ellenőriztük (20 település,
  1945 hely-kombináció); 2026. december 30-i vizsgálatkor a 2026-os URL
  404-et, a 2027-es érvényes adatot adott. Ez szolgáltatói állapot, nem
  feltételezhető állandónak.
- Natív tesztek: cutoff, több hulladéktípus, leap/évhatár, cím és körzet,
  csonka fájl, CRC, hiba utáni cache, BLE keret és Slave-profilmigráció.
  Az egyéni naptár JS/C bájtazonos kódolása, heti/havi ismétlés, évhatár,
  törlés, másolás és a webes explicit mentés/revízióteszt is része a csomagnak.
  Az ESP-IDF firmware-fordítás, tényleges HTTPS/SD és az összes kijelző
  vizuális/hardveres próbája külön ellenőrzendő a PR-ban. A PC-s LVGL
  regresszió a közös réteg tényleges objektumait is ellenőrzi a gyári
  témákon és a 4B szimulátoron (aktív/inaktív, megnyitás, bezárás, törlés).

## English summary

The Master either fetches the VERTIKAL calendar directly over HTTPS or
allows a custom two-year local calendar to be edited in the web interface.
It stores a
bounded verified SD cache, and publishes a compact authenticated GATT
snapshot to Slaves. Each display has an independent visibility setting.
A common static icon row and touch popup show tomorrow's collections and
today's until the configured cutoff. Custom template manifests may
override placement and individual icons. No Home Assistant installation
or source calendar data in the repository is required.
