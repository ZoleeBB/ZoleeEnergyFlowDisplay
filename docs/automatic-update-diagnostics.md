# Automatikus OTA-frissítés diagnosztikája

A részletes üzenetek a Rendszernaplóban és a webes eseménynaplóban jelennek meg.
A napló RAM-ban körkörös, ezért hiba után érdemes rögtön lementeni vagy
lefényképezni. A bővített naplózást tartalmazó firmware telepítése szükséges;
a korábbi általános hiba okát utólag nem lehet visszanyerni.

## Szakaszok

| Jelölés | Művelet |
| --- | --- |
| release | A GitHub legfrissebb kiadásának HTTPS-lekérése és JSON-feldolgozása |
| SHA256-lista | A SHA256SUMS.txt lekérése és az adott firmware bejegyzésének keresése |
| firmware | A bináris letöltése és írása, fogadott/várt bájtokkal |
| képfejléc | ESP-képazonosító, projektazonosító és verzió ellenőrzése |
| flash-nyitás | A cél OTA-partíció megnyitása |
| SHA256 | A teljes bináris ellenőrzőösszegének ellenőrzése |
| képellenőrzés | A flash-be írt ESP-kép végleges ellenőrzése |
| statisztika | A statisztika mentése az újraindítás előtt |
| aktiválás | A következő indulás OTA-partíciójának kiválasztása |

A HTTPS-sorban a cél host, az átirányítási lépés és a 10 másodperces
kérés-időkorlát látható. A HTTP-válasz után a státuszkód és a Content-Length
jelenik meg; az ismeretlen hossz jelzése önmagában nem hiba.
A szöveges válasz teljes idejének korlátja 30 s, a firmware-é 180 s.
A firmware előrehaladása ritkított bejegyzéseket kap, nem minden TCP-csomag után.

## Hiba értelmezése

Például egy `OTA hiba [release]` sor azt jelenti, hogy a folyamat még a
kiadási adatok lekérésénél/feldolgozásánál állt meg. A `[SHA256-lista]` már
az ellenőrzőösszeg-fájlt, a `[firmware]` pedig magát a binárist jelenti.
A következő hálózati sor `errno`, `TLS`, `mbedTLS` és `cert` mezői az
ESP-IDF kliens által elérhető részleteket adják. Ha a kliens nem ad részletes
okot, ezek nulla értékűek is lehetnek; nem helyettesítjük őket feltételezett okkal.
A `kód` a jelzett API hibakódja, HTTP-hibánál a státusz, olvasásnál a visszatérési
érték. A hiba szövege különbözteti meg a hálózati, méret-, SHA256-, flash-,
SD-mentési és aktiválási problémákat.

A napló csak hostnevet tartalmaz, aláírt letöltési URL-t vagy annak tokenjét nem.
A tanúsítvány-ellenőrzés, a letöltési korlátok, a verzió- és képellenőrzés,
a SHA256-ellenőrzés, valamint a következő napváltáskor történő újrapróbálás
szabálya változatlan marad.

## Kézi próba és memória

A `/update` oldalon az **Automatikus frissítés most** gomb azonnal elindítja
ugyanazt a GitHub-ellenőrzést, amely normál esetben napváltáskor fut.
Az éjszakai kapcsoló kikapcsolt állapota mellett is használható, és nem
módosítja a beállítást. A HTTP 202 csak a háttérfeladat elindítását jelenti,
nem a sikeres telepítést; az eredmény a rendszernaplóban látható.
A végpont a beállított webes hitelesítést és saját kérésfejlécet igényli.
Futó frissítés/újraindítás mellett 409, Wi-Fi vagy szabad task-memória
hiányában 503 választ ad. A kézi feltöltéssel és az éjszakai ellenőrzéssel
közös kizárást használ.

A firmware **nem kerül teljes egészében RAM-ba**, és nincs SD-n tárolt
átmeneti bináris: 4096 bájtos pufferből közvetlenül az inaktív OTA-partícióba
írunk. Az első 288 bájt ellenőrzése flash-írás előtt történik. A sorrendi
flash-törlés nem egyszerre törli a teljes firmware helyét, így rövidebb
törlési szakaszok váltakoznak a letöltéssel. A kézi Master-kérés a párosított
nagy és kis Slave-re is továbbmegy; a fogadást az eszköz saját naplója jelzi.
RAM kell a HTTPS/TLS-klienshez, a release JSON-jához (legfeljebb 65537 bájtos
szövegpuffer és a feldolgozott JSON) és a SHA256-listához (16385 bájtos puffer).
A két szöveges válasz nem él egyszerre a firmware-letöltéssel.

Az `OTA RAM` sorban a szabad belső RAM, a legnagyobb összefüggő belső blokk,
a szabad PSRAM és annak legnagyobb összefüggő blokkja is szerepel, bájtban.
Az utóbbi azért számít, mert elegendő összes szabad memória mellett is
meghiúsulhat egy nagyobb, egybefüggő foglalás. A napló mindegyik HTTPS-kapcsolat
előtt, a szövegpuffer foglalása előtt és memóriahiba esetén is készül.

A GitHub aláírt átirányítási URL-je hosszabb lehet 1024 bájtnál. Az ESP-IDF
HTTP-kliense a GET kérősort egyetlen TX-pufferben állítja össze, ezért ennek
mérete most legalább az aktuális URL hossza + 128 bájt (minimum 1024).
A korábbi fix 1024-es puffer nem fedte le a letöltő által megengedett
URL-hosszt. Ez javított lehetséges hibaforrás; a konkrét eszközhibát az új
naplóval lehet bizonyítani. Az URL hossza és a TX-puffer mérete naplózott,
a signed URL tartalma továbbra sem kerül naplóba.

## TLS-olvasási hiba a SHA256-listánál

Az ESP-IDF 5.5.4 `0x801d` kódja `ESP_ERR_MBEDTLS_SSL_READ_FAILED`,
tehát a már megnyitott TLS-kapcsolat adatolvasása hibázott. Ez önmagában
nem bizonyít memóriahiányt, a `cert=0` pedig nem jelez tanúsítványhibát.
A képernyőképen a release API 200-as válasza és annak teljes letöltése
sikerült; a következő, SHA256SUMS.txt-hez nyitott kapcsolat hibázott.

A TLS alapértelmezett belső RAM-foglalása a nagy PSRAM szabad területét
nem használta. Mindkét kijelzőprofil most a támogatott
`CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC` módot kéri, hogy a TLS-pufferek
a PSRAM-ból foglaljanak, több belső RAM-ot hagyva a Wi-Fi-nek és DMA-nak.
A hálózati hiba utáni memóriaállapot is naplózott, hogy a tényleges
eszközteszt ezt az okot megerősíthesse vagy kizárhassa. A változtatás
nem kapcsolja ki a TLS-, tanúsítvány- vagy firmware-ellenőrzést.

## TLS-kontextus hibája a kapcsolódás előtt (`0x8011`)

Az ESP-IDF 5.5.4 `0x8011` kódja `ESP_ERR_MBEDTLS_CTR_DRBG_SEED_FAILED`: a TLS
kontextusa még a kapcsolódás *előtt* elbukott. Ilyenkor a `kód=28674`
(`ESP_ERR_HTTP_CONNECT`), az `errno=0` és a `cert=0x0` is ezt erősíti: nem a
GitHub, nem a névfeloldás és nem a tanúsítvány a hibás. A `mbedTLS=1`
(`MBEDTLS_ERR_ERROR_GENERIC_ERROR`) általános kriptográfiai hiba, amelynek
leggyakoribb oka a kevés szabad belső RAM — a hiba melletti `OTA RAM` sor
ezt mutatja meg (`int=` és `max-int=`).

Ennek kezelésére:

- a kapcsolódási hiba után a letöltő 3 másodperc szünettel **kétszer
  újrapróbálkozik**, és ezt naplózza is; csak ezután adja fel,
- a `/diagnostics` és az `/api/diagnostics` a bekapcsolás óta mért
  **legkisebb szabad belső RAM**-ot is mutatja (`min_free_internal_kib`), így
  kiderül, hogy tartós szűkösségről vagy pillanatnyi mélypontról van-e szó,
- a témafrissítés ellenőrzése is naplózza a kérés előtti memóriaállapotot,
  és a háttérfeladatai (`tpl_check`, `template_raw`) PSRAM-ban tartják a
  vermüket, mert sem flash-írást, sem DMA-t nem végeznek onnan.

Ha a `min_free_internal_kib` tartósan alacsony, a TLS-hez kell belső RAM-ot
felszabadítani; a frissítés addig közvetlenül indulás után a legmegbízhatóbb,
amikor a legtöbb a szabad belső RAM.
