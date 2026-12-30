# Hulladéknaptár – fejlesztési terv és műszaki alapok / Waste collection calendar

**Fejlesztés alatt / Work in progress.** Az első lépés a szolgáltatói JSON-fájl
feldolgozása, a helyi naptári modell és a tárolási/időzítési segédek. Ebben a lépésben a készülék még nem
indít letöltést, a beállítások és a kijelző felülete még nem változnak.

## Adatforrás

A [tamasmarton/ha-hulladeknaptar](https://github.com/tamasmarton/ha-hulladeknaptar)
(MIT) projekt dokumentálja a VERTIKAL Group által közzétett formátumot:

`https://ugyfelszolgalat-vertikalgroup.hu/media/hulladeknaptar/data-{year}.json`

A firmware önálló, Home Assistant nélküli C-olvasót használ. A szolgáltató
naptáradatait nem másoljuk a repóba. A fájl `towns` mezője településeket,
egyszerű körzethivatkozásokat vagy utca→körzetlistát tartalmaz; a `sch`
mezőben a négy típus `v`, `s`, `z`, `f` jelöléseihez MMDD napok tartoznak.
A kiválasztott hely szöveges azonosítóit kell tárolni (nem az évenként változó
körzetindexet). Azonos utcán belüli több körzetnél explicit választás kell.

- `app_waste_provider.h`: bővíthető szolgáltatói interfész, kis blokkos olvasó.
- `app_waste_vertikal.c`: a fájl feldolgozása 1 KiB-os heap olvasópufferrel,
  teljes JSON-fa nélkül; 1 MiB állományméret-, 16-os mélység- és 16-os
  címhez tartozó körzetkorlát. A normál mezősorrendnél egy átmenet, megváltozott
  sorrendnél legfeljebb két átmenet. Az olvasó kifejezetten megkülönbözteti
  a hiányzó helyet, a többértelmű körzetet, az érvénytelen fájlt és az I/O-hibát.
- A szolgáltatói interfész `locations` callbackje települést, utcát és
  a többértelmű utca körzeteit sorolja fel folyamatosan, teljes lista
  heap-foglalása nélkül. A megszakítás megkülönböztetett eredmény.
- `app_waste_cache.c`: verziózott, CRC32-ellenőrzött, a szolgáltatóhoz és
  a pontos helyhez kötött egyéves fájlformátum (legfeljebb 1002 bájt); az
  azonos címet ellenőrző olvasó hiba esetén nem írja felül a korábbi adatot.
  03:00-s napi ütemezés, 3 órás retry, 7 napos elavulás; a runtime az SD
  atomi cseréjét és a tényleges hálózati munkát később valósítja meg.
- `app_waste_calendar.c`: évenként 368 bájtos, napokra indexelt négybites maszkok;
  két év tárolása esetén 736 bájt. A 30 napos lista az aktuális nappal kezdődik,
  a típusonkénti következő naptól függetlenül. A jelzés a holnapi típusok és a
  határidő előtt a mai típusok uniója. A hiányzó év külön lefedettségi állapot.
- `tests/test_waste_calendar.c`: szintetikus tesztadatok; UTC-idő és DST helyett
  a helyi naptári nap és perc bemenet, ékezetes címek, több körzet, szökőév,
  határidő, évváltás, hibás és csonka fájl, I/O-hiba. Hiba esetén a kimenet
  nem változik. Opcionálisan összevethető egy frissen letöltött élő fájllal.

## Következő integrációs lépések (még nem kész funkciók)

- Master webes Hulladéknaptár fül: szolgáltató → település → utca → szükség
  esetén körzet; kapcsoló, master megjelenítés és helyi határidő (08:00).
- A letöltés ritkán, 03:00-kor induljon, 3 órás hiba utáni újrapróbálással,
  decembertől a következő évre is. HTTPS ellenőrzés, feltételes GET,
  rövid ideig élő háttérfeladat, firmware-/sablonfrissítés elsőbbsége.
  A forrást először staging fájlba kell olvasni; a címet és évet ellenőrző
  kivonat csak sikeres lezárás után cserélje le a korábbi érvényes naptárat.
  A forrásfájl ne maradjon a RAM-ban. Hét nap sikertelen frissítés után
  figyelmeztetés, de továbbra is az érvényes cache alapján jelezzen.
- Konfiguráció a mentésben; a naptár ne legyen a biztonsági mentés része.
  Alaphelyzetbe állításkor törlendő. Eltérő címhez tartozó cache soha ne jelenjen meg.
- Mindkét slave megvalósítás: kijelzőnkénti kapcsoló, a Master által előállított
  kompakt adatok verziózott BLE-átadása, hiányos átadás elvetése; nincs önálló
  internetes lekérés. A 10,1-es Master és slave, valamint 4B felület ellenőrzendő.
- Közös piktogramok: natív kijelzőméretű, előre dekódolt **RGB565A8** (2 bájt
  RGB565 színsík és 1 bájt alfa pixelenként, LVGL elrendezés). Nem kell PNG-t
  futásidőben kibontani. Csak az elfogadott és méretezett ikonok kerülnek a repóba,
  az eredeti látványterv nem. A kompakt és az aktív kukásautó natív méreteit
  külön kell előállítani; a végleges méretet a két hardver és a témafejléc
  tényleges elrendezésével egyeztetni. Eszközön mért teljesítmény még nincs.
- Témafelülírás: öt opcionális, egyedileg kiválasztható képfájl a témán belül,
  a központi alapértelmezés maradjon a hiányzó felülírás esetén. A meglévő
  `app_template_raw` RGB565A8 segédfájl-készítést kell használni a képek
  telepítéskori ellenőrzéséhez és előre skálázásához; ne legyen új PNG dekóder.
  Ellenőrizni kell a 32 asset/raw kapacitást, mindkét témamegjelenítést,
  a beépített Rendszer témát és a témaszerkesztő előnézetét.
- Közös fejléc alatti statikus jelvény, inaktív állapot, hiányos naptár jelzése,
  Hold-ablak mintájára részletek, ezzel azonos viselkedés az összes témán.

## English summary

The provider-independent local-date model and streaming VERTIKAL parser are
implemented first. The parser does not require Home Assistant, a full JSON
DOM or country-wide in-memory schedules. Only the two selected yearly masks
are retained for the eventual display. Tests cover year boundaries, cutoff,
combined types, invalid input and address ambiguity. Networking, SD cache file I/O,
web settings, theme overrides, final native-size icons and BLE/display
integration remain to be implemented; this is not yet a user-visible feature.
