/* Kizárólag a Loxone Master energiaoldalain, az LVGL-zár alatt élő nézet.
 * A popup csak megnyitáskor foglal widgeteket; a Slave protokoll változatlan. */
#include "app_grid_current.h"

static struct
{
    lv_obj_t *trigger[3], *popup;
    lv_obj_t *value[LX_CURRENT_COUNT], *percent[LX_CURRENT_COUNT], *bar[LX_CURRENT_COUNT];
    lx_grid_currents_t current;
    int64_t touched;
    bool night;
    unsigned triggers;
} grid_current_ui;

static void grid_current_close(void)
{
    if (grid_current_ui.popup)
    {
        lv_obj_delete(grid_current_ui.popup);
        grid_current_ui.popup = NULL;
    }
}

static void grid_current_reset(void)
{
    memset(&grid_current_ui, 0, sizeof(grid_current_ui));
}

static bool grid_current_enabled(const lx_grid_currents_t *s)
{
    return s_cfg.data_recept_mode == APP_DATA_LOXONE && !s_cfg.energy_flow_disabled &&
           s->breaker_amps > 0 && s->configured_mask;
}

static void grid_current_timeout(void)
{
    if (grid_current_ui.popup &&
        (loxone_display_is_held() || s_pair_pad ||
         esp_timer_get_time() - grid_current_ui.touched >= APP_GRID_CURRENT_POPUP_US))
        grid_current_close();
}

static void grid_current_touch(lv_event_t *event)
{
    grid_current_ui.touched = esp_timer_get_time();
    if (lv_event_get_code(event) == LV_EVENT_CLICKED && lv_event_get_user_data(event))
        grid_current_close();
}

static void grid_current_rows(void)
{
    const lx_grid_currents_t *s = &grid_current_ui.current;
    for (unsigned i = 0; i < LX_CURRENT_COUNT; ++i)
    {
        char value[32], percent[32];
        bool valid = (s->valid_mask & (1U << i)) != 0;
        unsigned level = 0;
        uint32_t color = 0x8293A3;
        if (valid)
        {
            char amp[20];
            fmt_dec(amp, sizeof(amp), s->amps[i], 1);
            snprintf(value, sizeof(value), "%s A", amp);
            snprintf(percent, sizeof(percent), "%.0f%%", 100 * s->amps[i] / s->breaker_amps);
            level = app_grid_current_bar(s->amps[i], s->breaker_amps);
            color = app_grid_current_color(s->amps[i], s->breaker_amps);
        }
        else
        {
            snprintf(value, sizeof(value), "—");
            snprintf(percent, sizeof(percent), "%s", s->configured_mask & (1U << i) ?
                     tr("Nincs adat", "No data") : tr("Nincs párosítva", "Not mapped"));
        }
        label_text_if_changed(grid_current_ui.value[i], value);
        label_text_if_changed(grid_current_ui.percent[i], percent);
        if (lv_bar_get_value(grid_current_ui.bar[i]) != (int32_t)level)
            lv_bar_set_value(grid_current_ui.bar[i], (int32_t)level, LV_ANIM_OFF);
        bg_color_if_changed(grid_current_ui.bar[i], c(color), LV_PART_INDICATOR);
    }
}

static void grid_current_open(lv_event_t *event)
{
    (void)event;
    if (grid_current_ui.popup || s_pair_pad || loxone_display_is_held() ||
        s_view != VIEW_DASHBOARD || !grid_current_enabled(&grid_current_ui.current))
        return;

    bool night = grid_current_ui.night;
    uint32_t ink = night ? 0xF1F7FF : 0x152E4A;
    uint32_t muted = night ? 0xA7BDD6 : 0x425D73;
    const int bar_x = 100, bar_width = 600, bar_h = 32;
    const int marker_x = bar_x + bar_width * APP_GRID_CURRENT_LIMIT_MARK / APP_GRID_CURRENT_BAR_MAX;
    grid_current_ui.touched = esp_timer_get_time();
    grid_current_ui.popup = shape(s_screen, 0, 0, W, H, 0x041329, 0);
    bg_opa_if_changed(grid_current_ui.popup, LV_OPA_60, 0);
    lv_obj_remove_flag(grid_current_ui.popup, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(grid_current_ui.popup, grid_current_touch, LV_EVENT_CLICKED, &grid_current_ui);
    lv_obj_t *panel = shape(grid_current_ui.popup, 190, 160, 900, 480,
                            night ? 0x182F4C : 0xFFFFFF, 24);
    lv_obj_set_style_bg_grad_color(panel, c(night ? 0x091C32 : 0xE2EFFA), 0);
    lv_obj_set_style_bg_grad_dir(panel, LV_GRAD_DIR_VER, 0);
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(panel, grid_current_touch, LV_EVENT_PRESSING, NULL);
    lbl(panel, tr("Hálózati fázisterhelés", "Grid phase current"), 32, 19, APP_FONT_28, ink);
    lv_obj_t *close = shape(panel, 836, 12, 48, 48, night ? 0x304866 : 0xDFEAF4, 24);
    lv_obj_center(lbl(close, "X", 0, 0, APP_FONT_22, ink));
    lv_obj_add_event_cb(close, grid_current_touch, LV_EVENT_CLICKED, &grid_current_ui);

    char amount[24], text[100];
    fmt_dec(amount, sizeof(amount), grid_current_ui.current.breaker_amps, 1);
    snprintf(text, sizeof(text), "%s: %s A", tr("Kismegszakító (fázisonként)", "Circuit breaker (per phase)"), amount);
    lbl(panel, text, 32, 72, APP_FONT_20, muted);

    static const char *const phases[] = {"L1", "L2", "L3"};
    for (unsigned i = 0; i < LX_CURRENT_COUNT; ++i)
    {
        int y = 130 + (int)i * 83;
        lbl(panel, phases[i], 32, y + 2, APP_FONT_28, ink);
        lv_obj_t *bar = grid_current_ui.bar[i] = lv_bar_create(panel);
        lv_obj_remove_style_all(bar);
        lv_obj_set_pos(bar, bar_x, y);
        lv_obj_set_size(bar, bar_width, bar_h);
        lv_obj_set_style_radius(bar, 8, LV_PART_MAIN);
        lv_obj_set_style_bg_color(bar, c(night ? 0x354A61 : 0xD4E1EC), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);
        lv_obj_set_style_radius(bar, 8, LV_PART_INDICATOR);
        lv_bar_set_range(bar, 0, APP_GRID_CURRENT_BAR_MAX);
        lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        /* A kontrasztos, szaggatott vonal a kitöltés fölött is megmarad. */
        static const lv_point_precise_t line_points[] = {{0, 0}, {0, 40}};
        lv_obj_t *marker = lv_line_create(panel);
        lv_line_set_points(marker, line_points, 2);
        lv_obj_set_pos(marker, marker_x, y - 4);
        lv_obj_set_style_line_width(marker, 3, 0);
        lv_obj_set_style_line_color(marker, c(night ? 0xF5FAFF : 0x132A43), 0);
        lv_obj_set_style_line_dash_width(marker, 5, 0);
        lv_obj_set_style_line_dash_gap(marker, 4, 0);
        lv_obj_remove_flag(marker, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        grid_current_ui.value[i] = lbl(panel, "", 721, y - 5, APP_FONT_22, ink);
        grid_current_ui.percent[i] = lbl(panel, "", 721, y + 23, APP_FONT_16, muted);
    }

    lbl(panel, "0 A", bar_x, 365, APP_FONT_16, muted);
    snprintf(text, sizeof(text), "%s A", amount);
    lv_obj_t *threshold = lbl(panel, text, marker_x - 60, 365, APP_FONT_16, ink);
    lv_obj_set_width(threshold, 120);
    lv_obj_set_style_text_align(threshold, LV_TEXT_ALIGN_CENTER, 0);
    fmt_dec(amount, sizeof(amount), grid_current_ui.current.breaker_amps * 1.25, 1);
    snprintf(text, sizeof(text), "%s A", amount);
    lv_obj_t *maximum = lbl(panel, text, bar_x + bar_width - 100, 365, APP_FONT_16, muted);
    lv_obj_set_width(maximum, 100);
    lv_obj_set_style_text_align(maximum, LV_TEXT_ALIGN_RIGHT, 0);
    lbl(panel, tr("Szaggatott vonal: névleges érték  ·  95%-tól piros",
                  "Dashed line: rated current  ·  Red from 95%"), 32, 419, APP_FONT_18, muted);
    grid_current_rows();
}

/* Az érintési terület a meglévő ikon fölött átlátszó; csak konfigurálva él.
 * Ikon nélküli témánál a meglévő rendszerikon jelenhet meg kis méretben. */
static void grid_current_bind(lv_obj_t *parent, int x, int y, int w, int h,
                              int icon_x, int icon_y, int icon_size, bool night)
{
    if (s_cfg.data_recept_mode != APP_DATA_LOXONE || s_cfg.energy_flow_disabled ||
        grid_current_ui.triggers >= sizeof(grid_current_ui.trigger) / sizeof(grid_current_ui.trigger[0]))
        return;
    lv_obj_t *area = lv_obj_create(parent);
    lv_obj_remove_style_all(area);
    lv_obj_set_pos(area, x, y);
    lv_obj_set_size(area, w, h);
    lv_obj_add_flag(area, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_GESTURE_BUBBLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(area, LV_OBJ_FLAG_SCROLLABLE);
    if (icon_size > 0)
    {
        lv_obj_t *icon = lv_image_create(area);
        lv_image_set_src(icon, &app_img_grid);
        lv_image_set_scale(icon, (unsigned)icon_size * 256 / app_img_grid.header.w);
        lv_obj_align(icon, LV_ALIGN_CENTER, icon_x + icon_size / 2 - x - w / 2,
                     icon_y + icon_size / 2 - y - h / 2);
        lv_obj_remove_flag(icon, LV_OBJ_FLAG_CLICKABLE);
    }
    lv_obj_add_event_cb(area, grid_current_open, LV_EVENT_SHORT_CLICKED, NULL);
    grid_current_ui.trigger[grid_current_ui.triggers++] = area;
    grid_current_ui.night = night;
}

static void grid_current_update(const lx_grid_currents_t *next)
{
    if (!grid_current_ui.triggers)
        return;
    bool enabled = grid_current_enabled(next);
    for (unsigned i = 0; i < grid_current_ui.triggers; ++i)
    {
        if (enabled)
            lv_obj_remove_flag(grid_current_ui.trigger[i], LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(grid_current_ui.trigger[i], LV_OBJ_FLAG_HIDDEN);
    }
    /* Új névleges érték esetén az állandó feliratok is változnának:
     * ne maradjon a korábbi skála nyitva. */
    if (grid_current_ui.popup && (!enabled ||
        next->breaker_amps != grid_current_ui.current.breaker_amps))
        grid_current_close();
    bool changed = next->valid_mask != grid_current_ui.current.valid_mask ||
                   next->configured_mask != grid_current_ui.current.configured_mask;
    for (unsigned i = 0; i < LX_CURRENT_COUNT; ++i)
        if (next->amps[i] != grid_current_ui.current.amps[i])
            changed = true;
    grid_current_ui.current = *next;
    if (grid_current_ui.popup && changed)
        grid_current_rows();
}
