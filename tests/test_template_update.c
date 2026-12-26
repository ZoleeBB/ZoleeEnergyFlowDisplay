/* A valódi háttérfolyamat késői UI-nyugtával, töredezett HTTP-válasszal
 * és ideiglenes könyvtárral. A teszt nem kér hálózatot vagy SD-kártyát. */
#include <assert.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "esp_heap_caps.h"
#define MALLOC_CAP_DMA 8
static bool fail_ram;
static void *heap_caps_malloc(size_t size, uint32_t caps)
{
    assert(caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    assert(size <= 32769);
    return fail_ram ? NULL : malloc(size);
}
static void *heap_caps_calloc(size_t count, size_t size, uint32_t caps)
{
    assert(caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    return fail_ram ? NULL : calloc(count, size);
}
static const char *esp_err_to_name(esp_err_t err)
{
    (void)err;
    return "error";
}
#define uxTaskGetStackHighWaterMark(task) 1024
#include "../main/app_template_update.c"

static bool locked, sd, https, acknowledge, truncate_image, fail_write;
static unsigned requests, installs, stale, blocks;
static void (*job)(void);
static struct http_client
{
    const char *json;
    size_t length, pos;
} response;

bool app_ota_post_template(void (*run)(void))
{
    if (job)
        return false;
    job = run;
    return true;
}
static void run_job(void)
{
    assert(job);
    job();
    job = NULL;
    assert(!locked && !sd && !https && !app_template_update_ui_request());
}
bool app_ota_try_background_https(void)
{
    assert(!https);
    https = true;
    return true;
}
void app_ota_end_background_https(void)
{
    assert(https);
    https = false;
}
void vTaskDelay(TickType_t ticks)
{
    (void)ticks;
    assert(!sd && !locked);
    unsigned request = app_template_update_ui_request();
    if (!request)
        return;
    if (!acknowledge)
        stale = request;
    else
    {
        app_template_update_ui_ready(stale);
        assert(app_template_update_ui_request() == request);
        app_template_update_ui_ready(request);
    }
}
SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    return (SemaphoreHandle_t)(void *)&locked;
}
int xSemaphoreTake(SemaphoreHandle_t lock, TickType_t timeout)
{
    assert(lock && !locked && timeout == portMAX_DELAY);
    locked = true;
    return pdTRUE;
}
int xSemaphoreGive(SemaphoreHandle_t lock)
{
    assert(lock && locked);
    locked = false;
    return pdTRUE;
}
size_t heap_caps_get_free_size(uint32_t caps)
{
    (void)caps;
    return 11679;
}
size_t heap_caps_get_largest_free_block(uint32_t caps)
{
    (void)caps;
    return 7424;
}
void app_events_add(app_event_level_t level, const char *format, ...)
{
    (void)level;
    (void)format;
}
int64_t esp_timer_get_time(void) { return 1; }
const esp_app_desc_t *esp_app_get_description(void)
{
    static const esp_app_desc_t app = {.version = "v3.2.0"};
    return &app;
}
esp_err_t esp_crt_bundle_attach(void *cfg)
{
    (void)cfg;
    return ESP_OK;
}
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *cfg)
{
    assert(https && !sd && !locked && !app_template_update_ui_request());
    requests++;
    response = (struct http_client){0};
    if (strstr(cfg->url, "contents/templates"))
        response.json = "[{\"type\":\"dir\",\"name\":\"09-test\"}]";
    if (strstr(cfg->url, "template.json"))
        response.json = "{\"version\":2}";
    response.length = response.json ? strlen(response.json) : 2 * PNG_BLOCK + 13;
    return &response;
}
esp_err_t esp_http_client_set_header(esp_http_client_handle_t c, const char *key, const char *value)
{
    assert(c && key && value);
    return ESP_OK;
}
esp_err_t esp_http_client_open(esp_http_client_handle_t c, int length)
{
    assert(c && !length);
    return ESP_OK;
}
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t c) { return c->length; }
int esp_http_client_get_status_code(esp_http_client_handle_t c) { return c ? 200 : 500; }
int64_t esp_http_client_get_content_length(esp_http_client_handle_t c)
{
    return c->json ? (int64_t)c->length : -1;
}
int esp_http_client_read(esp_http_client_handle_t c, char *buffer, int size)
{
    assert(!sd && https && size > 0);
    if (!c->json && truncate_image && c->pos >= PNG_BLOCK)
        return 0;
    size_t n = c->length - c->pos;
    if (n > (size_t)size)
        n = size;
    if (n > 997)
        n = 997;
    for (size_t i = 0; i < n; i++, c->pos++)
        buffer[i] = c->json ? c->json[c->pos] : (char)(c->pos % 251);
    return (int)n;
}
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t c)
{
    return c->pos == c->length;
}
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t c)
{
    assert(c && !sd);
    return ESP_OK;
}
esp_err_t app_storage_lock(void)
{
    assert(!sd);
    sd = true;
    return ESP_OK;
}
void app_storage_unlock(void)
{
    assert(sd);
    sd = false;
}
bool app_templates_sd_write(FILE *file, const void *data, size_t size)
{
    assert(sd && size <= PNG_BLOCK);
    blocks++;
    return !(fail_write && ftell(file) > 0) && fwrite(data, 1, size, file) == size;
}
const char *app_templates_download_stage(void) { return "."; }
void app_templates_download_reset(void)
{
    remove("template.json");
    remove("preview-dark.png");
    remove("preview-light.png");
}
bool app_templates_safe_id(const char *id) { return !strcmp(id, "09-test"); }
bool app_templates_safe_asset(const char *name) { return strstr(name, ".png") != NULL; }
unsigned app_templates_list(app_template_info_t *out, unsigned capacity, char active[33])
{
    assert(capacity && !active);
    *out = (app_template_info_t){.id = "09-test", .version = 1};
    return 1;
}
esp_err_t app_templates_install_downloaded(char error[160])
{
    (void)error;
    assert(!https && !sd);
    FILE *file = fopen("preview-dark.png", "rb");
    assert(file);
    for (unsigned i = 0; i < 2 * PNG_BLOCK + 13; i++)
        assert(fgetc(file) == (int)(i % 251));
    assert(fgetc(file) == EOF);
    fclose(file);
    installs++;
    return ESP_OK;
}

int main(void)
{
    char directory[] = "/tmp/zolee-templates-XXXXXX";
    assert(mkdtemp(directory) && chdir(directory) == 0);
    assert(app_template_update_check() == ESP_OK);
    assert(app_template_update_check() == ESP_ERR_INVALID_STATE);
    run_job();
    assert(stale && !requests && s_state == APP_TEMPLATE_UPDATE_ERROR);
    acknowledge = true;
    assert(app_template_update_check() == ESP_OK);
    run_job();
    assert(requests == 2 && s_state == APP_TEMPLATE_UPDATE_READY);
    for (int i = 0; i < 3; i++)
    {
        truncate_image = i == 0;
        fail_write = i == 1;
        fail_ram = i == 2;
        assert(app_template_update_install("all") == ESP_OK);
        run_job();
        assert(!installs && s_state == APP_TEMPLATE_UPDATE_ERROR && s_items[0].installed == 1);
        assert(!fopen("preview-light.png", "rb"));
    }
    fail_ram = false;
    blocks = 0;
    assert(app_template_update_install("09-test") == ESP_OK);
    run_job();
    assert(installs == 1 && blocks == 7 && s_items[0].installed == 2);
    assert(s_state == APP_TEMPLATE_UPDATE_READY);
    app_templates_download_reset();
    assert(chdir("/") == 0 && rmdir(directory) == 0);
    puts("Template update OK");
    return 0;
}
