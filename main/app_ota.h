#pragma once
#include "esp_err.h"
#include <stdbool.h>
#include "app_config.h"

/* OTA próba-image ötperces automatikus validációjának elindítása. */
esp_err_t app_ota_start_validation_task(void);
/* A beállítás, tájolás és Slave-kapcsolatfigyelő által kért újraindítás csak
 * az új firmware véglegesítése után biztonságos. Normál bootnál nincs várás. */
bool app_ota_validation_pending(void);
void app_ota_wait_for_validation(void);

/* Indulás után egyszer: ha az előző OTA visszaállt, naplózza a verzióját és –
 * ha az alkalmazás még le tudta írni – a visszaállás okát is. A RAM-napló a
 * következő újraindításig megőrzi, így a Slave diagnosztikáján is látszik. */
void app_ota_report_boot_state(void);

/* Napváltásra ébresztett, opcionális GitHub OTA-feladat indítása. */
esp_err_t app_ota_start_auto_update(const app_config_t *cfg);

/* Kézi OTA, automatikus OTA és webes újraindítás nem futhat párhuzamosan. */
bool app_ota_try_begin_operation(void);
void app_ota_end_operation(void);
/* Igaz, amíg ilyen művelet fut: a kijelző ilyenkor statikus üzenetre vált. */
bool app_ota_operation_active(void);

/* Kizárólagos témafrissítés a már létező OTA-feladat vermén.
 * A visszatérő függvényt a worker hívja, majd feloldja a foglalást. */
bool app_ota_post_template(void (*run)(void));
/* Témafrissítés közben a mintavétel folytatódhat, a HTTPS közös marad. */
bool app_ota_inverter_paused(void);

/* Egy rövid életű, kimenő inverteres HTTPS-munkamenet fér el egyszerre.
 * Foglaltságkor a lekérdezés később próbálkozik, a webes mentés elérhető marad. */
bool app_ota_try_background_https(void);
void app_ota_end_background_https(void);

/* Ugyanazon GitHub-ellenőrzés azonnali, aszinkron indítása; az éjszakai
 * kapcsolót nem módosítja, kikapcsolt automatikánál is tesztelhető. */
esp_err_t app_ota_request_auto_update(void);
/* Mindkét Slave ezt hívja; a foglaltság/Wi-Fi átmeneti hiánya nem fogyasztja el a kérést. */
void app_ota_poll_remote_request(void);

/* Egy opcionális, korlátos háttérmunka a meglévő OTA-vermen. Az azonos
 * várakozó run/argument pár összevonódik; a callback futása közbeni új
 * beadás megmarad. OTA kérés és aktív művelet mindig elsőbbséget kap.
 * False: a worker még nem indult, vagy másik callback vár a slotban.
 * A callback minden zár nélkül fut; az argumentum élettartamáért a hívó
 * felel. A callback az időközben indult OTA-t maga is ellenőrizze. */
bool app_ota_background_post(void (*run)(void *), void *argument);
