/* A release-választás tiszta, hálózatfüggetlen szabályai. */
#include "app_ota_release.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static bool version(const char *text, uint32_t parts[3], bool *prerelease)
{
    if (!text || !*text || strlen(text) > 31)
        return false;
    if (*text == 'v')
        text++;
    for (unsigned i = 0; i < 3; i++)
    {
        const char *start = text;
        uint64_t value = 0;
        while (*text >= '0' && *text <= '9')
        {
            value = value * 10 + (unsigned)(*text++ - '0');
            if (value > UINT32_MAX)
                return false;
        }
        if (text == start || (text - start > 1 && *start == '0'))
            return false;
        parts[i] = (uint32_t)value;
        if (i < 2 && *text++ != '.')
            return false;
    }
    *prerelease = *text == '-';
    if (*prerelease)
    {
        if (!*++text)
            return false;
        for (; *text; text++)
        {
            if (!isalnum((unsigned char)*text) && *text != '-' && *text != '.')
                return false;
        }
    }
    return *text == 0;
}

bool app_ota_version_newer(const char *candidate, const char *current)
{
    uint32_t next[3], running[3];
    bool next_pre, running_pre;
    if (!candidate || candidate[0] != 'v' || !version(candidate, next, &next_pre) || next_pre ||
        !version(current, running, &running_pre))
        return false;
    for (unsigned i = 0; i < 3; i++)
    {
        if (next[i] != running[i])
            return next[i] > running[i];
    }
    return running_pre;
}

static const char *string(const cJSON *root, const char *key)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(root, key);
    return cJSON_IsString(item) ? item->valuestring : NULL;
}

static int hex(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

/* A saját webes manifestben mindkét kiválasztott fájl ujjlenyomata kötelező. */
static bool digest(const cJSON *asset, uint8_t out[32])
{
    const char *value = string(asset, "digest");
    if (!value || strlen(value) != 71 || strncmp(value, "sha256:", 7))
        return false;
    value += 7;
    for (unsigned i = 0; i < 32; i++)
    {
        int a = hex(value[i * 2]), b = hex(value[i * 2 + 1]);
        if (a < 0 || b < 0)
            return false;
        out[i] = (uint8_t)((a << 4) | b);
    }
    return true;
}

bool app_ota_release_parse(const cJSON *root,
                           const char *current,
                           size_t partition_size,
                           bool hosted,
                           app_ota_release_t *out)
{
    const cJSON *draft = cJSON_GetObjectItemCaseSensitive(root, "draft");
    const cJSON *pre = cJSON_GetObjectItemCaseSensitive(root, "prerelease");
    const char *tag = string(root, "tag_name");
    const cJSON *schema = cJSON_GetObjectItemCaseSensitive(root, "schema_version");
    if (!out || !cJSON_IsFalse(draft) || !cJSON_IsFalse(pre) ||
        (hosted && (!cJSON_IsNumber(schema) || schema->valuedouble != 1)) ||
        !app_ota_version_newer(tag, current))
        return false;
    app_ota_release_t result = {0};
    snprintf(result.tag, sizeof(result.tag), "%s", tag);
    snprintf(result.filename, sizeof(result.filename), APP_OTA_ASSET_PREFIX "-%s-ota.bin", tag);
    const char *base = hosted ? APP_OTA_HOST_BASE : APP_OTA_RELEASE_BASE;
    snprintf(result.url, sizeof(result.url), "%s%s/%s", base, tag, result.filename);
    snprintf(result.checksums_url, sizeof(result.checksums_url), "%s%s/SHA256SUMS.txt", base, tag);
    bool image = false, checksums = false;
    const cJSON *asset;
    cJSON_ArrayForEach(asset, cJSON_GetObjectItemCaseSensitive(root, "assets"))
    {
        const char *name = string(asset, "name");
        if (!name)
            continue;
        bool is_image = !strcmp(name, result.filename);
        bool is_checksums = !strcmp(name, "SHA256SUMS.txt");
        if (!is_image && !is_checksums)
            continue;
        const char *url = string(asset, "browser_download_url");
        const char *state = string(asset, "state");
        const cJSON *size = cJSON_GetObjectItemCaseSensitive(asset, "size");
        if (!url || !state || strcmp(state, "uploaded") || !cJSON_IsNumber(size) ||
            !isfinite(size->valuedouble))
            return false;
        double bytes = size->valuedouble;
        if (is_image)
        {
            if (image || strcmp(url, result.url) || bytes < 288 || bytes > partition_size ||
                bytes > UINT32_MAX || bytes != (uint32_t)bytes ||
                (hosted && !digest(asset, result.firmware_sha256)))
                return false;
            result.size = (uint32_t)bytes;
            image = true;
        }
        else
        {
            if (checksums || strcmp(url, result.checksums_url) || bytes <= 0 ||
                bytes > 16384 || bytes != (unsigned)bytes ||
                (hosted && !digest(asset, result.checksums_sha256)))
                return false;
            checksums = true;
        }
    }
    if (!image || !checksums)
        return false;
    *out = result;
    return true;
}

bool app_ota_checksum_parse(const char *text, const char *filename, uint8_t sha256[32])
{
    if (!text || !filename || !sha256)
        return false;
    bool found = false;
    for (const char *line = text; *line;)
    {
        const char *end = strchr(line, '\n');
        if (!end)
            end = line + strlen(line);
        size_t length = (size_t)(end - line);
        if (length && line[length - 1] == '\r')
            length--;
        if (length == 66 + strlen(filename) && line[64] == ' ' &&
            (line[65] == ' ' || line[65] == '*') && !memcmp(line + 66, filename, strlen(filename)))
        {
            if (found)
                return false;
            for (unsigned i = 0; i < 32; i++)
            {
                int a = hex(line[i * 2]), b = hex(line[i * 2 + 1]);
                if (a < 0 || b < 0)
                    return false;
                sha256[i] = (uint8_t)((a << 4) | b);
            }
            found = true;
        }
        line = *end ? end + 1 : end;
    }
    return found;
}

/* Saját forrásnál csak a stabil jegyzék és a firmware útvonala kerülhet ide.
 * A pontos verzió- és fájlnevet a manifest ellenőrzése külön megköveteli. */
bool app_ota_host_url(const char *url)
{
    return url && (!strcmp(url, APP_OTA_HOST_API) ||
                   !strncmp(url, APP_OTA_HOST_BASE, sizeof(APP_OTA_HOST_BASE) - 1));
}

bool app_ota_download_url_allowed(const char *url)
{
    if (app_ota_host_url(url))
        return true;
    if (!url || strncmp(url, "https://", 8))
        return false;
    const char *host = url + 8;
    const char *end = strchr(host, '/');
    if (!end)
        return false;
    static const char *const hosts[] = {"api.github.com",
                                        "github.com",
                                        "release-assets.githubusercontent.com",
                                        "objects.githubusercontent.com"};
    for (unsigned i = 0; i < sizeof(hosts) / sizeof(hosts[0]); i++)
    {
        if ((size_t)(end - host) == strlen(hosts[i]) &&
            !strncmp(host, hosts[i], (size_t)(end - host)))
            return true;
    }
    return false;
}
