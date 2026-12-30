/* Hulladéknaptár: Master-only webes konfiguráció és streamelt helylista. */
#include "app_waste_runtime.h"
#include "app_waste_page.h"

static bool waste_web_allowed(httpd_req_t *req)
{
    if (!authorize(req)) return false;
    if (s_web_mode != APP_DATA_SLAVE) return true;
    httpd_resp_set_status(req, "403 Forbidden");
    httpd_resp_sendstr(req, "Master only");
    return false;
}

static esp_err_t waste_page(httpd_req_t *req)
{
    if (!waste_web_allowed(req)) return ESP_OK;
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return app_web_send_page(req, app_waste_page, s_hu);
}

static esp_err_t waste_status(httpd_req_t *req)
{
    if (!waste_web_allowed(req)) return ESP_OK;
    app_waste_display_t display;
    app_waste_display_get(&display);
    cJSON *root = cJSON_CreateObject();
    if (!root) return settings_memory_error(req);
    cJSON_AddBoolToObject(root, "busy", app_waste_runtime_busy());
    cJSON_AddNumberToObject(root, "year", app_waste_runtime_catalog_year());
    cJSON_AddNumberToObject(root, "last_sync", (double)display.last_sync);
    cJSON_AddBoolToObject(root, "stale", display.stale);
    cJSON_AddNumberToObject(root, "coverage_through", display.summary.coverage_through);
    cJSON *peers = cJSON_AddArrayToObject(root, "slaves");
    app_slave_presence_snapshot_t *snapshot = malloc(sizeof(*snapshot));
    if (peers && snapshot && app_slave_presence_service_snapshot(snapshot)) {
        cJSON_AddNumberToObject(root, "revision", snapshot->revision);
        cJSON_AddNumberToObject(root, "saved_revision", snapshot->saved_revision);
        for (unsigned i = 0; i < APP_SLAVE_PRESENCE_MAX_PEERS; ++i) {
            app_slave_presence_peer_t *peer = &snapshot->table.peers[i];
            char id[APP_SLAVE_PRESENCE_ID_SIZE];
            if (!peer->used || !app_slave_identity_id(&peer->identity, id)) continue;
            cJSON *item = cJSON_CreateObject();
            if (!item) break;
            cJSON_AddStringToObject(item, "id", id);
            cJSON_AddStringToObject(item, "name", peer->profile.name);
            cJSON_AddBoolToObject(item, "visible", !peer->profile.waste_hidden);
            cJSON_AddItemToArray(peers, item);
        }
    }
    free(snapshot);
    char *json = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!json) return settings_memory_error(req);
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t result = httpd_resp_sendstr(req, json);
    cJSON_free(json);
    return result;
}

typedef struct {httpd_req_t *req; bool first; esp_err_t result;} waste_list_response_t;
static bool waste_list_emit(void *context, const char *name)
{
    waste_list_response_t *response = context;
    cJSON *item = cJSON_CreateString(name);
    char *json = item ? cJSON_PrintUnformatted(item) : NULL;
    cJSON_Delete(item);
    if (!json) return false;
    if (!response->first) response->result = httpd_resp_send_chunk(response->req, ",", 1);
    if (response->result == ESP_OK)
        response->result = httpd_resp_send_chunk(response->req, json, strlen(json));
    cJSON_free(json);
    response->first = false;
    return response->result == ESP_OK;
}

static const char *waste_web_string(cJSON *root, const char *key)
{
    cJSON *v = cJSON_GetObjectItemCaseSensitive(root, key);
    return cJSON_IsString(v) && strlen(v->valuestring) < APP_WASTE_MAX_NAME ? v->valuestring : NULL;
}
static esp_err_t waste_action(httpd_req_t *req)
{
    if (!waste_web_allowed(req)) return ESP_OK;
    char header[8];
    if (httpd_req_get_hdr_value_str(req, "X-Zolee-Settings", header, sizeof header) != ESP_OK ||
        strcmp(header, "1") || req->content_len < 2 || req->content_len > 2048)
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid request");
    char *body = malloc(req->content_len + 1);
    if (!body) return settings_memory_error(req);
    size_t read = 0;
    while (read < req->content_len) {
        int n = httpd_req_recv(req, body + read, req->content_len - read);
        if (n <= 0) {free(body); return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Incomplete request");}
        read += n;
    }
    body[read] = 0;
    cJSON *root = cJSON_ParseWithLength(body, read + 1);
    free(body);
    const char *action = waste_web_string(root, "action");
    if (action && !strcmp(action, "refresh")) {
        cJSON_Delete(root);
        if (!app_waste_runtime_request()) {
            httpd_resp_set_status(req, "503 Service Unavailable");
            return httpd_resp_sendstr(req, "{\"ok\":false}");
        }
        return httpd_resp_sendstr(req, "{\"ok\":true}");
    }
    if (action && !strcmp(action, "locations")) {
        const char *level = waste_web_string(root, "level");
        app_waste_place_t place = {waste_web_string(root, "town"), waste_web_string(root, "street"), NULL};
        int kind = !level ? -1 : !strcmp(level, "town") ? APP_WASTE_TOWNS :
            !strcmp(level, "street") && place.town ? APP_WASTE_STREETS :
            !strcmp(level, "district") && place.town && place.street ? APP_WASTE_DISTRICTS : -1;
        if (kind >= 0) {
            httpd_resp_set_type(req, "application/json; charset=utf-8");
            waste_list_response_t response = {req, true, httpd_resp_send_chunk(req, "{\"items\":[", 10)};
            app_waste_result_t result = response.result == ESP_OK ?
                app_waste_runtime_locations(kind, &place, waste_list_emit, &response) : APP_WASTE_CANCELLED;
            cJSON_Delete(root);
            if (response.result != ESP_OK) return response.result;
            esp_err_t sent = httpd_resp_sendstr_chunk(req, result == APP_WASTE_OK ?
                "],\"ok\":true}" : "],\"ok\":false}");
            return sent == ESP_OK ? httpd_resp_send_chunk(req, NULL, 0) : sent;
        }
    }
    if (action && !strcmp(action, "slave")) {
        const char *id = waste_web_string(root, "id");
        cJSON *revision = cJSON_GetObjectItemCaseSensitive(root, "revision");
        cJSON *visible = cJSON_GetObjectItemCaseSensitive(root, "visible");
        app_slave_presence_snapshot_t *snapshot = malloc(sizeof(*snapshot));
        bool ok = false;
        if (id && cJSON_IsBool(visible) && cJSON_IsNumber(revision) &&
            revision->valuedouble >= 1 && revision->valuedouble <= UINT32_MAX &&
            floor(revision->valuedouble) == revision->valuedouble && snapshot &&
            app_slave_presence_service_snapshot(snapshot) && snapshot->revision == (uint32_t)revision->valuedouble) {
            for (unsigned i=0; i<APP_SLAVE_PRESENCE_MAX_PEERS; ++i) {
                app_slave_presence_peer_t *peer = &snapshot->table.peers[i];
                char peer_id[APP_SLAVE_PRESENCE_ID_SIZE];
                if (peer->used && app_slave_identity_id(&peer->identity, peer_id) && !strcmp(id, peer_id)) {
                    peer->profile.waste_hidden = !cJSON_IsTrue(visible);
                    ok = app_slave_presence_service_update(&peer->identity, &peer->profile, snapshot->revision);
                    break;
                }
            }
        }
        free(snapshot);
        cJSON_Delete(root);
        if (ok) return httpd_resp_sendstr(req, "{\"ok\":true}");
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_sendstr(req, "{\"ok\":false}");
    }
    cJSON_Delete(root);
    return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid action");
}

static esp_err_t waste_register(httpd_handle_t server)
{
    if (s_web_mode == APP_DATA_SLAVE) return ESP_OK;
    const httpd_uri_t routes[] = {
        {.uri="/waste", .method=HTTP_GET, .handler=waste_page},
        {.uri="/api/waste", .method=HTTP_GET, .handler=waste_status},
        {.uri="/api/waste", .method=HTTP_POST, .handler=waste_action},
    };
    for (unsigned i=0; i<sizeof(routes)/sizeof(routes[0]); ++i) {
        esp_err_t result = httpd_register_uri_handler(server, &routes[i]);
        if (result != ESP_OK) return result;
    }
    return ESP_OK;
}
