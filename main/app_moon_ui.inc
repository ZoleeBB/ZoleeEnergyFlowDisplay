/* Csak a 09-es téma hozza létre. Minden hívó az LVGL-zárat tartja. */
typedef struct {
    lv_image_dsc_t dsc;
    lv_obj_t *obj;
} moon_image_t;

static struct {
    moon_image_t disc, large;
    lv_obj_t *percent, *bold, *shadow, *mask;
    int64_t stamp, touched;
    int x, y;
    bool night;
} lunar;

static void moon_image_free(moon_image_t *img)
{
    if (img->dsc.data) {
        lv_image_cache_drop(&img->dsc);
        free((void *)img->dsc.data);
    }
    *img = (moon_image_t){0};
}

static bool moon_image_draw(moon_image_t *img, lv_obj_t *parent, int n, const app_moon_t *m)
{
    if (!img->obj) {
        unsigned cap = n <= 48 ? 48 : n;
        img->dsc.data = heap_caps_malloc(cap*cap*4, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!img->dsc.data) return false;
        img->obj = lv_image_create(parent);
        if (!img->obj) {
            moon_image_free(img);
            return false;
        }
    }
    lv_image_cache_drop(&img->dsc);
    img->dsc.header = (lv_image_header_t){
        .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_ARGB8888,
        .w = n, .h = n, .stride = n*4
    };
    img->dsc.data_size = n*n*4;
    app_moon_pixels((uint32_t *)img->dsc.data, n, m);
    lv_image_set_src(img->obj, &img->dsc);
    lv_obj_set_size(img->obj, n, n);
    lv_obj_invalidate(img->obj);
    return true;
}

static void moon_close(void)
{
    if (!lunar.mask) return;
    lv_obj_delete(lunar.mask);
    lunar.mask = NULL;
    moon_image_free(&lunar.large);
}

static void moon_timeout(void)
{
    if (lunar.mask && esp_timer_get_time() - lunar.touched >= 30000000) moon_close();
}

static void moon_reset(void)
{
    /* A szülő képernyő gyermekei ekkor már megszűntek. */
    moon_image_free(&lunar.large);
    moon_image_free(&lunar.disc);
    memset(&lunar, 0, sizeof lunar);
}

static void moon_touch(lv_event_t *event)
{
    lunar.touched = esp_timer_get_time();
    if (lv_event_get_code(event) == LV_EVENT_CLICKED && lv_event_get_user_data(event))
        moon_close();
}

static const char *moon_phase_name(const app_moon_t *m)
{
    int pct = lroundf(100*m->fraction);
    if (!pct) return tr("Újhold","New moon");
    if (pct == 100) return tr("Telihold","Full moon");
    if (pct == 50) return m->waxing ? tr("Első negyed","First quarter") : tr("Utolsó negyed","Last quarter");
    if (m->waxing) return pct < 50 ? tr("Növekvő sarló","Waxing crescent") : tr("Növekvő Hold","Waxing gibbous");
    return pct < 50 ? tr("Fogyó sarló","Waning crescent") : tr("Fogyó Hold","Waning gibbous");
}

static void moon_time_text(char *out, int minute, int days)
{
    if (minute < 0 || minute >= 1440) {
        strcpy(out, "-");
        return;
    }
    const char *day = days == -1 ? tr("Tegnap ", "Yesterday ") : days == 0 ? tr("Ma ", "Today ") :
                      days == 1 ? tr("Holnap ", "Tomorrow ") : "";
    if (days < -1 || days > 1)
        snprintf(out, 64, "%+d %s %02d:%02d", days, tr("nap","days"), minute/60, minute%60);
    else
        snprintf(out, 64, "%s%02d:%02d", day, minute/60, minute%60);
}

static void moon_row(lv_obj_t *panel, int x, int row, const char *name, const char *value)
{
    int y = 185 + row*32;
    lbl(panel, name, x, y, APP_FONT_18, lunar.night ? 0xA7BDD6 : 0x425D73);
    lv_obj_t *v = lbl(panel, value, x+175, y, APP_FONT_18, lunar.night ? 0xF5FAFF : 0x162E48);
    lv_obj_set_width(v, 208);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, 0);
}

static void moon_open(lv_event_t *event)
{
    (void)event;
    if (s_pair_pad || loxone_display_is_held() || lunar.mask || !s_animation_sample.sun_position_valid) return;
    const app_energy_sample_t *s = &s_animation_sample;
    app_moon_t m;
    app_sky_get(&m);
    if (llabs((int64_t)time(NULL) - m.stamp) > 120) m = (app_moon_t){0};
    lunar.night = s->night_mode;
    lunar.touched = esp_timer_get_time();
    uint32_t ink = lunar.night ? 0xF1F7FF : 0x152E4A;
    lunar.mask = shape(s_screen, 0, 0, 1280, 800, 0x041329, 0);
    bg_opa_if_changed(lunar.mask, LV_OPA_60, 0);
    lv_obj_remove_flag(lunar.mask, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(lunar.mask, moon_touch, LV_EVENT_CLICKED, &lunar);
    lv_obj_t *panel = shape(lunar.mask, 190, 100, 900, 600, lunar.night ? 0x182F4C : 0xFFFFFF, 24);
    lv_obj_set_style_bg_grad_color(panel, c(lunar.night ? 0x091C32 : 0xE2EFFA), 0);
    lv_obj_set_style_bg_grad_dir(panel, LV_GRAD_DIR_VER, 0);
    lv_obj_add_event_cb(panel, moon_touch, LV_EVENT_PRESSING, NULL);
    lbl(panel, tr("Nap és Hold", "Sun and Moon"), 32, 19, APP_FONT_28, ink);
    lv_obj_t *close = shape(panel, 836, 12, 48, 48, lunar.night ? 0x304866 : 0xDFEAF4, 24);
    lv_obj_center(lbl(close, "X", 0, 0, APP_FONT_22, ink));
    lv_obj_add_event_cb(close, moon_touch, LV_EVENT_CLICKED, &lunar);
    lv_obj_t *divider = shape(panel, 449, 77, 2, 329, lunar.night ? 0x35526F : 0xC6D9EB, 0);
    lv_obj_remove_flag(divider, LV_OBJ_FLAG_CLICKABLE);
    if (solar_journey.sun) {
        lv_obj_t *sun = lv_image_create(panel);
        lv_image_set_src(sun, solar_journey.sun);
        lv_image_set_scale(sun, 84*256/solar_journey.sun->header.w);
        lv_obj_set_pos(sun, 63, 94);
    }
    lbl(panel, tr("Nap","Sun"), 150, 98, APP_FONT_28, ink);
    if (m.stamp && moon_image_draw(&lunar.large, panel, 88, &m))
        lv_obj_set_pos(lunar.large.obj, 488, 70);
    lbl(panel, tr("Hold","Moon"), 603, 82, APP_FONT_28, ink);
    lbl(panel, m.stamp ? moon_phase_name(&m) : "-", 603, 120, APP_FONT_18, ink);
    char b[64];
    int rise = s->sunrise_minute, set = s->sunset_minute;
    moon_time_text(b, rise, 0);
    moon_row(panel, 34, 0, tr("Napkelte","Sunrise"), b);
    moon_time_text(b, set, 0);
    moon_row(panel, 34, 1, tr("Napnyugta","Sunset"), b);
    snprintf(b, sizeof b, "%.1f°", s->sun_altitude_deg);
    moon_row(panel, 34, 2, tr("Napmagasság","Altitude"), b);
    snprintf(b, sizeof b, "%.1f°", s->sun_azimuth_deg);
    moon_row(panel, 34, 3, tr("Azimut","Azimuth"), b);
    int length = (set-rise+1440)%1440;
    snprintf(b, sizeof b, "%d h %02d min", length/60, length%60);
    moon_row(panel, 34, 4, tr("Nappal hossza","Day length"), rise >= 0 && set >= 0 && length ? b : "-");
    moon_time_text(b, m.minutes[0], m.days[0]);
    moon_row(panel, 484, 0, tr("Holdkelte","Moonrise"), m.rise ? b : "-");
    moon_time_text(b, m.minutes[1], m.days[1]);
    moon_row(panel, 484, 1, tr("Holdnyugta","Moonset"), m.set ? b : "-");
    snprintf(b, sizeof b, "%.1f°", (double)m.altitude);
    moon_row(panel, 484, 2, tr("Holdmagasság","Altitude"), m.located ? b : "-");
    snprintf(b, sizeof b, "%.1f°", (double)m.azimuth);
    moon_row(panel, 484, 3, tr("Azimut","Azimuth"), m.located ? b : "-");
    snprintf(b, sizeof b, "%d%%", (int)lroundf(100*m.fraction));
    moon_row(panel, 484, 4, tr("Megvilágítottság","Illumination"), m.stamp ? b : "-");
    snprintf(b, sizeof b, "%.0f km", (double)m.km);
    moon_row(panel, 484, 5, tr("Távolság","Distance"), m.stamp ? b : "-");
    for (int i = 2; i < 4; ++i) {
        int y = 431 + (i-2)*51;
        const char *name = i == 2 ? tr("Következő telihold","Next full moon") : tr("Következő újhold","Next new moon");
        lbl(panel, name, 34, y, APP_FONT_20, ink);
        time_t today = m.stamp;
        struct tm dt;
        strcpy(b, "-");
        if (m.stamp && localtime_r(&today, &dt)) {
            dt.tm_mday += m.days[i];
            dt.tm_hour = 12;
            dt.tm_isdst = -1;
            mktime(&dt);
            snprintf(b, sizeof b, "%04d.%02d.%02d.   %02d:%02d", dt.tm_year+1900, dt.tm_mon+1,
                     dt.tm_mday, m.minutes[i]/60, m.minutes[i]%60);
        }
        lbl(panel, b, 361, y, APP_FONT_20, ink);
        snprintf(b, sizeof b, "%d %s", m.days[i], tr("nap", m.days[i] == 1 ? "day" : "days"));
        lbl(panel, m.stamp ? b : "-", 735, y, APP_FONT_20, ink);
    }
    if (!m.located)
        lbl(panel, tr("A teljes holdjáráshoz add meg a koordinátákat a Master webes beállításaiban.",
                      "Set the coordinates on the Master settings page for local Moon data."),
            34, 549, APP_FONT_16, ink);
}

static void moon_bind(lv_obj_t *obj)
{
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_ext_click_area(obj, 7);
    lv_obj_add_event_cb(obj, moon_open, LV_EVENT_SHORT_CLICKED, NULL);
}

static void moon_track(const cJSON *e, int sun_x, int sun_y, bool night, bool active)
{
    app_moon_t m;
    app_sky_get(&m);
    time_t now = time(NULL);
    bool show = active && m.located && m.above && m.rise && m.set > m.rise &&
                now >= m.rise && now < m.set && llabs((int64_t)now-m.stamp) <= 120;
    if (lunar.disc.obj) {
        weather_visibility(lunar.disc.obj, show);
        weather_visibility(lunar.percent, show);
        weather_visibility(lunar.shadow, show);
        weather_visibility(lunar.bold, show);
    }
    if (!show) return;
    int size = app_moon_size(m.km);
    if (lunar.stamp != m.stamp || !lunar.disc.obj) {
        bool first = !lunar.disc.obj;
        if (!moon_image_draw(&lunar.disc, s_dash, size, &m)) return;
        if (first) {
            moon_bind(lunar.disc.obj);
            lunar.shadow = lbl(s_dash, "", 0, 0, APP_FONT_14, night ? 0x081321 : 0xFFFFFF);
            lunar.percent = lbl(s_dash, "", 0, 0, APP_FONT_14, night ? 0xFFFFFF : 0x132F54);
            lv_obj_set_style_text_align(lunar.percent, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_style_text_align(lunar.shadow, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_width(lunar.percent, 52);
            lv_obj_set_width(lunar.shadow, 52);
            /* Félkövér hatás a meglévő 14-es számjegyekkel, új font nélkül. */
            lunar.bold = lbl(s_dash, "", 0, 0, APP_FONT_14, night ? 0xFFFFFF : 0x132F54);
            lv_obj_set_width(lunar.bold, 52);
            lv_obj_set_style_text_align(lunar.bold, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_style_text_opa(lunar.bold, LV_OPA_60, 0);
            template_status_front();
        }
        char text[8];
        snprintf(text, sizeof text, "%d%%", (int)lroundf(m.fraction*100));
        label_text_if_changed(lunar.percent, text);
        label_text_if_changed(lunar.shadow, text);
        label_text_if_changed(lunar.bold, text);
        lunar.stamp = m.stamp;
        double travel = (double)(m.stamp - m.rise)/(m.set - m.rise);
        journey_point(cJSON_GetObjectItem(e, "day_path"), travel, &lunar.x, &lunar.y);
    }
    /* A feliratnak is maradjon hely a két korong között. */
    int x = lunar.x, y = lunar.y;
    /* A meredek szakaszokon a függőleges emelés önmagában a Napba
     * húzhatná az alacsonyabb Holdat. A pálya külső normálisa szétválasztja őket. */
    double d = hypot(x-sun_x, y-sun_y);
    double k = fmin(1, fmax(0, (110-d)/65));
    k = k*k*(3-2*k);
    int lift = (int)lround((size/2+47)*k);
    double tilt = fmin(.86, fmax(-.86, (x-468)/420.0));
    x += (int)lround(tilt*lift);
    y -= (int)lround(sqrt(1-tilt*tilt)*lift);
    if (x < size/2+3) x = size/2+3;
    if (y < size/2+3) y = size/2+3;
    int label_y = y+size/2+3;
    if (abs(x-sun_x) < 52 && abs(label_y+9-sun_y) < 35) label_y = y-size/2-21;
    if (label_y < 1) label_y = 1;
    int label_x = x-26;
    if (label_x < 0) label_x = 0;
    /* A felső cím és az állapotbuborék mellett maradjon olvasható a százalék. */
    int bottom = s_animation_sample.status == 1 ? 94 : 161;
    if (label_x < 464 && label_y < bottom) {
        label_y = bottom + 2;
        if (abs(label_y+9-sun_y) < 34 && abs(x-sun_x) < 52)
            label_x = sun_x + 31;
    }
    lv_obj_set_pos(lunar.disc.obj, x-size/2, y-size/2);
    lv_obj_set_pos(lunar.percent, label_x, label_y);
    lv_obj_set_pos(lunar.shadow, label_x+1, label_y+1);
    lv_obj_set_pos(lunar.bold, label_x+1, label_y);
}
