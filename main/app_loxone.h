#pragma once
#include "app_config.h"
#include "cJSON.h"
/* Minden hálózati és SD művelet a háttérfeladatban fut. */
/* A régi display.touch_wake_seconds egyszeri alapérték az új jelenlétprofilhoz. */
esp_err_t app_loxone_start(uint32_t presence_default_seconds);
cJSON *app_loxone_web_state(void);
/* Mentés, illetve mentés nélküli kapcsolatteszt/listázás; aszinkron feladat. */
esp_err_t app_loxone_request(const cJSON *request, bool save);

#include "app_loxone_home_model.h"
cJSON *app_loxone_home_web_state(void);
esp_err_t app_loxone_home_request(const cJSON *request, char error[LX_HOME_ERROR_SIZE]);

#include "app_loxone_home_runtime.h"
/* UI-híváskor a pillanatkép memóriáját a hívó biztosítja, SD/hálózat nélkül. */
bool app_loxone_home_snapshot(lx_home_config_t *config, lx_home_values_t *values,
                              unsigned *revision, bool *connected,
                              bool *command_pending, char status[LX_HOME_ERROR_SIZE]);
esp_err_t app_loxone_home_command(const char *card_id, lx_home_command_t action);

typedef struct
{
    lx_intercom_config_t config;
    bool ringing, connected, gate_supported, command_pending;
    bool audio_active;
    bool audio_elsewhere, ringtone_silenced;
    unsigned revision;
    char status[LX_HOME_ERROR_SIZE];
} app_intercom_snapshot_t;
bool app_loxone_intercom_snapshot(app_intercom_snapshot_t *out);
/* Védett Slave RPC: a generációellenőrzés és a sorba helyezés atomi. */
esp_err_t app_loxone_intercom_gate_request(unsigned revision);
/* A teszthang real-time ciklusát nem várakoztatja a Loxone mutexére.
 * Foglalt állapotnál a következő blokkban újra ellenőrizhető a leállítás. */
bool app_loxone_intercom_call_permitted(unsigned revision, bool active);
/* Kizárólag a helyi videófeladatnak, a webes válaszba soha nem kerül jelszó. */
bool app_loxone_intercom_credentials(unsigned revision, char username[96], char password[LX_PASSWORD_MAX]);

/* Kijelzővezérlő Loxone-állapotok (jelenlét, postaláda). A `configured` a mentett
 * párosítást jelzi; a `valid` csak élő kapcsolaton, már beérkezett értéknél igaz. */
typedef struct
{
    bool configured, valid, active;
} app_loxone_signal_t;
typedef struct
{
    app_loxone_signal_t presence, mail;
    lx_presence_config_t presence_config;
    unsigned presence_revision;
    lx_grid_currents_t grid_currents;
} app_loxone_signals_t;
bool app_loxone_signals(app_loxone_signals_t *out);

#include "app_energy_assistant.h"
/* A teljes kártyakonfiguráció helyett legfeljebb 12 kis fogyasztóbejegyzés. */
bool app_loxone_assistant_snapshot(app_assistant_consumers_t *out);

#include "app_ev_charging.h"
/* Kisméretű RAM-pillanatkép, csak az autós témához szükséges adatokkal. */
bool app_loxone_ev_snapshot(app_ev_charging_t *out);

#include "app_loxone_lighting_service.h"
#include "app_loxone_irc_service.h"
#include "app_loxone_shading_service.h"
