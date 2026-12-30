/* Közös (Master és mindkét Slave) megjelenítőréteg. A hálózatot és az SD-t nem éri el. */
#include "app_waste_ui.h"
#include "app_waste_assets.h"
#include "app_waste_display.h"
#ifndef APP_WASTE_DESKTOP
#include "esp_timer.h"
#endif
#include <stdio.h>
#include <string.h>
#include <time.h>

LV_FONT_DECLARE(app_font_20);
LV_FONT_DECLARE(app_font_28);

static const lv_image_dsc_t *const defaults[] = {
    &app_waste_icon_truck, &app_waste_icon_inactive, &app_waste_icon_mixed,
    &app_waste_icon_recycling, &app_waste_icon_green, &app_waste_icon_tree,
    &app_waste_icon_paper, &app_waste_icon_plastic_metal, &app_waste_icon_glass, &app_waste_icon_bio
};
static struct {
    lv_obj_t *parent, *screen, *subtitle, *subtitle_shadow, *row, *images[1 + APP_WASTE_KIND_COUNT], *popup, *warning;
    const lv_image_dsc_t *icons[APP_WASTE_UI_ICONS];
    int x,y;
    bool night,hu,compact,shown,warned;
    unsigned active;
    int64_t touched;
} ui;

static int64_t now_us(void)
{
#ifdef APP_WASTE_DESKTOP
    return (int64_t)lv_tick_get()*1000;
#else
    return esp_timer_get_time();
#endif
}
static const char *tr(const char *hu, const char *en) {return ui.hu ? hu : en;}
static const char *kind(unsigned i)
{
    static const char *const hu[]={"Kommunális", "Szelektív", "Zöldhulladék", "Fenyőfa",
        "Papír", "Műanyag és fém", "Üveg", "Konyhai biohulladék"};
    static const char *const en[]={"Mixed waste", "Recycling", "Garden waste", "Christmas tree",
        "Paper", "Plastic and metal", "Glass", "Kitchen biowaste"};
    return ui.hu ? hu[i] : en[i];
}
static lv_obj_t *shape(lv_obj_t *parent,int x,int y,int w,int h,uint32_t color,lv_opa_t opacity)
{
    lv_obj_t *obj=lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj,x,y);lv_obj_set_size(obj,w,h);
    lv_obj_set_style_bg_color(obj,lv_color_hex(color),0);
    lv_obj_set_style_bg_opa(obj,opacity,0);
    lv_obj_remove_flag(obj,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_GESTURE_BUBBLE);
    return obj;
}
static lv_obj_t *label(lv_obj_t *parent,const char *text,int x,int y,int width,bool title,uint32_t color)
{
    lv_obj_t *obj=lv_label_create(parent);
    lv_obj_set_pos(obj,x,y);lv_obj_set_width(obj,width);
    lv_obj_set_style_text_font(obj,title?&app_font_28:&app_font_20,0);
    lv_obj_set_style_text_color(obj,lv_color_hex(color),0);
    lv_label_set_long_mode(obj,LV_LABEL_LONG_WRAP);lv_label_set_text(obj,text);
    return obj;
}
static void date_text(char out[16],app_waste_date_t date)
{
    if (!date) strcpy(out,"—");
    else snprintf(out,16,"%04u.%02u.%02u.",(unsigned)date/10000,(unsigned)date/100%100,(unsigned)date%100);
}
static void set_image(lv_obj_t *obj,unsigned icon,int x,int y,int w,int h)
{
    const lv_image_dsc_t *d=ui.icons[icon];
    lv_image_set_src(obj,d);
    lv_image_set_pivot(obj,0,0);
    lv_image_set_scale_x(obj,w*256/d->header.w);
    lv_image_set_scale_y(obj,h*256/d->header.h);
    lv_obj_set_pos(obj,x,y);
    lv_obj_remove_flag(obj,LV_OBJ_FLAG_CLICKABLE);
}
void app_waste_ui_close(void)
{
    if(ui.popup){lv_obj_delete(ui.popup);ui.popup=NULL;}
}
static void touched(lv_event_t *event)
{
    ui.touched=now_us();
    if(lv_event_get_code(event)==LV_EVENT_CLICKED && lv_event_get_user_data(event)) app_waste_ui_close();
}
static void open_popup(lv_event_t *event)
{
    (void)event;
    if(ui.compact||ui.popup||!ui.shown||!ui.screen)return;
    app_waste_display_t s;app_waste_display_get(&s);
    if(!s.enabled||!s.visible)return;
    lv_obj_update_layout(ui.screen);
    int w=lv_obj_get_width(ui.screen),h=lv_obj_get_height(ui.screen);
    int pw=w>900?820:w-60,ph=h-100;
    uint32_t ink=ui.night?0xF1F7FF:0x162E48,bg=ui.night?0x182F4C:0xFFFFFF;
    ui.touched=now_us();
    ui.popup=shape(ui.screen,0,0,w,h,0x041329,LV_OPA_60);
    lv_obj_add_flag(ui.popup,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(ui.popup,touched,LV_EVENT_CLICKED,&ui);
    lv_obj_t *panel=shape(ui.popup,(w-pw)/2,(h-ph)/2,pw,ph,bg,LV_OPA_COVER);
    lv_obj_set_style_radius(panel,24,0);
    lv_obj_add_flag(panel,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(panel,touched,LV_EVENT_PRESSING,NULL);
    label(panel,tr("Hulladéknaptár","Waste calendar"),24,16,pw-95,true,ink);
    lv_obj_t *close=shape(panel,pw-58,10,46,46,ui.night?0x304866:0xDFEAF4,LV_OPA_COVER);
    lv_obj_set_style_radius(close,23,0);
    lv_obj_add_flag(close,LV_OBJ_FLAG_CLICKABLE);
    label(close,"X",15,8,36,true,ink);
    lv_obj_add_event_cb(close,touched,LV_EVENT_CLICKED,&ui);
    lv_obj_t *body=shape(panel,18,65,pw-36,ph-82,bg,LV_OPA_TRANSP);
    lv_obj_add_flag(body,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(body,LV_DIR_VER);
    lv_obj_add_event_cb(body,touched,LV_EVENT_PRESSING,NULL);
    lv_obj_add_event_cb(body,touched,LV_EVENT_SCROLL,NULL);
    char place[3*APP_WASTE_DISPLAY_NAME+12];
    if (s.manual)
        snprintf(place, sizeof place, "%s", tr("Egyéni naptár", "Custom calendar"));
    else
        snprintf(place,sizeof place,"%s%s%s%s%s",s.town,s.street[0]?" · ":"",s.street,
                 s.district[0]?" · ":"",s.district);
    lv_obj_t *p=label(body,place,6,0,pw-55,false,ink);
    lv_obj_update_layout(p);
    int y=lv_obj_get_height(p)+12;
    if(s.stale||!s.summary.today_known||!s.summary.tomorrow_known||!s.summary.window_complete){
        p=label(body,s.stale?tr("Figyelem: a mentett naptár legalább 7 napja nem frissült.",
            "Warning: calendar has not been refreshed for at least 7 days."):
            tr("A naptár lefedettsége hiányos; az ismeretlen nap nem jelent üres napot.",
               "Calendar coverage is incomplete; unknown days are not collection-free."),
            6,y,pw-55,false,ui.night?0xFFC260:0x9E4300);
        lv_obj_update_layout(p);y+=lv_obj_get_height(p)+12;
    }
    if (!s.manual) {
        char sync[96],stamp[32]="—";
        time_t when=(time_t)s.last_sync;struct tm tm_value;
#ifdef _WIN32
        if(s.last_sync&&localtime_s(&tm_value,&when)==0)strftime(stamp,sizeof stamp,"%Y.%m.%d. %H:%M",&tm_value);
#else
        if(s.last_sync&&localtime_r(&when,&tm_value))strftime(stamp,sizeof stamp,"%Y.%m.%d. %H:%M",&tm_value);
#endif
        snprintf(sync,sizeof sync,"%s %s",tr("Utolsó ellenőrzés:","Last check:"),stamp);
        label(body,sync,6,y,pw-55,false,ink);y+=36;
    }
    label(body,tr("Következő szállítás típusonként","Next collection by type"),6,y,pw-55,true,ink);y+=42;
    uint8_t supported = s.summary.supported ? s.summary.supported : APP_WASTE_LEGACY_ALL;
    for(unsigned i=0;i<APP_WASTE_KIND_COUNT;i++){
        if (!(supported & (1U << i))) continue;
        lv_obj_t *img=lv_image_create(body);set_image(img,i+2,8,y,32,36);
        char date[16];date_text(date,s.summary.next[i]);
        char line[96];snprintf(line,sizeof line,"%s: %s",kind(i),date);
        label(body,line,52,y+6,pw-105,false,ink);y+=43;
    }
    y+=12;label(body,tr("A következő 30 nap","Next 30 days"),6,y,pw-55,true,ink);y+=44;
    int events_width = pw - 55;
#ifndef APP_WASTE_COMPACT_ONLY
    /* A kép a görgethető tartalom része, nem a szövegre helyezett réteg.
     * A teljes 30 napos lista hosszú sorai a bal oszlopban tördelődnek.
     * Hosszú helynév/figyelmeztetés esetén a kép is lejjebb kerül. */
    const int art_w = app_waste_popup_art.header.w;
    const int art_h = app_waste_popup_art.header.h;
    const int art_x = pw - 36 - art_w - 16;
    if (art_x >= 6 + 250 + 16)
    {
        events_width = art_x - 6 - 16;
        int art_y = LV_MAX(y, ph - 82 - art_h - 12);
        lv_obj_t *illustration = lv_image_create(body);
        lv_image_set_src(illustration, &app_waste_popup_art);
        lv_obj_set_pos(illustration, art_x, art_y);
        lv_obj_remove_flag(illustration, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    }
#endif
    if(!s.summary.count){
        label(body,s.summary.window_complete?tr("Nincs tervezett szállítás.","No scheduled collection."):
            tr("Nincs ismert esemény.","No known event."),6,y,events_width,false,ink);
    }else{
        /* Egyetlen szöveges lista: nincs 30 külön widget. */
        char *events=lv_malloc(30*128+1);
        if(events){
            size_t used=0;events[0]=0;
            for(unsigned i=0;i<s.summary.count;i++){
                char date[16];date_text(date,s.summary.events[i].date);
                int n=snprintf(events+used,30*128+1-used,"%s",date);
                if(n<0||(size_t)n>=30*128+1-used)break;
                used+=(size_t)n;
                bool first=true;
                for(unsigned k=0;k<APP_WASTE_KIND_COUNT;k++)if(s.summary.events[i].kinds&(1U<<k)){
                    n=snprintf(events+used,30*128+1-used,"%s%s",first?"  ":", ",kind(k));
                    if(n<0||(size_t)n>=30*128+1-used)break;
                    used+=(size_t)n;first=false;
                }
                if(used+1<30*128){events[used++]='\n';events[used]=0;}
            }
            label(body,events,6,y,events_width,false,ink);
            lv_free(events);
        }
    }
}

void app_waste_ui_bind(lv_obj_t *parent,lv_obj_t *screen,int x,int y,bool night,bool hu,bool compact,
                       const lv_image_dsc_t *const overrides[APP_WASTE_UI_ICONS],lv_obj_t *subtitle,lv_obj_t *subtitle_shadow)
{
    ui.parent=parent;ui.screen=screen;ui.x=x;ui.y=y;ui.night=night;ui.hu=hu;ui.compact=compact;ui.subtitle=subtitle;ui.subtitle_shadow=subtitle_shadow;
    for(unsigned i=0;i<APP_WASTE_UI_ICONS;i++)ui.icons[i]=overrides&&overrides[i]?overrides[i]:defaults[i];
    if(overrides&&overrides[0]&&!overrides[1])ui.icons[1]=overrides[0];
    ui.active=UINT32_MAX;
}
void app_waste_ui_update(bool allowed)
{
    if(!ui.parent)return;
    app_waste_display_t s;app_waste_display_get(&s);
    bool show=allowed&&s.enabled&&s.visible&&(!ui.compact||s.summary.active);
    if(ui.popup&&(!show||now_us()-ui.touched>=30000000))app_waste_ui_close();
    if(!show){
        if(ui.row){lv_obj_delete(ui.row);ui.row=NULL;ui.warning=NULL;memset(ui.images,0,sizeof ui.images);}
        if(ui.shown&&ui.subtitle)lv_obj_remove_flag(ui.subtitle,LV_OBJ_FLAG_HIDDEN);
        if(ui.shown&&ui.subtitle_shadow)lv_obj_remove_flag(ui.subtitle_shadow,LV_OBJ_FLAG_HIDDEN);
        ui.shown=false;ui.active=UINT32_MAX;return;
    }
    if(!ui.row){
        ui.row=shape(ui.parent,ui.x,ui.y,208,38,0,LV_OPA_TRANSP);
        /* A kis Slave csak jelzést ad, nem nyit részletes ablakot. */
        if (!ui.compact)
        {
            lv_obj_add_flag(ui.row,LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(ui.row,open_popup,LV_EVENT_CLICKED,NULL);
        }
        else
            lv_obj_remove_flag(ui.row,LV_OBJ_FLAG_CLICKABLE);
        for(unsigned i=0;i<=APP_WASTE_LEGACY_COUNT;i++)ui.images[i]=lv_image_create(ui.row);
        if(ui.subtitle)lv_obj_add_flag(ui.subtitle,LV_OBJ_FLAG_HIDDEN);
        if(ui.subtitle_shadow)lv_obj_add_flag(ui.subtitle_shadow,LV_OBJ_FLAG_HIDDEN);
        ui.warning=shape(ui.row,0,0,8,8,0xF9A825,LV_OPA_COVER);
        lv_obj_set_style_radius(ui.warning,4,0);
        lv_obj_remove_flag(ui.warning,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(ui.warning,LV_OBJ_FLAG_HIDDEN);
        ui.warned=false;ui.shown=true;ui.active=UINT32_MAX;
    }
    bool warning = !ui.compact && (s.stale || !s.summary.today_known || !s.summary.tomorrow_known);
    bool changed = ui.active != s.summary.active;
    if (changed) {
        ui.active = s.summary.active;
        bool active = ui.active != 0;
        unsigned count = 0;
        for (unsigned i = 0; i < APP_WASTE_KIND_COUNT; ++i)
            if (ui.active & (1U << i)) ++count;
        /* Az összes téma a már ellenőrzött 208×38-as területet használja.
         * Az ötödik típustól arányosan zsugorodik a teljes piktogramsor. */
        int scale = count > APP_WASTE_LEGACY_COUNT ? 208 * 256 / (60 + 37 * count) : 256;
        int truck_w = active ? 56 * scale / 256 : 36;
        int truck_h = active ? 36 * scale / 256 : 24;
        set_image(ui.images[0], active ? 0 : 1, 0, (36 - truck_h) / 2, truck_w, truck_h);
        lv_obj_set_style_image_opa(ui.images[0], active ? LV_OPA_COVER : (lv_opa_t)89, 0);
        int x = 60 * scale / 256;
        unsigned slot = 1;
        for (unsigned i = 0; i < APP_WASTE_KIND_COUNT; ++i) {
            if (!(ui.active & (1U << i))) continue;
            if (!ui.images[slot]) {
                ui.images[slot] = lv_image_create(ui.row);
                if (!ui.images[slot]) break;
            }
            int height = 36 * scale / 256;
            set_image(ui.images[slot], i + 2, x, (36 - height) / 2, 32 * scale / 256, height);
            lv_obj_remove_flag(ui.images[slot], LV_OBJ_FLAG_HIDDEN);
            x += 37 * scale / 256;
            ++slot;
        }
        for (unsigned i = slot; i <= APP_WASTE_KIND_COUNT; ++i) {
            if (!ui.images[i]) continue;
            if (i <= APP_WASTE_LEGACY_COUNT) {
                lv_obj_add_flag(ui.images[i], LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_delete(ui.images[i]);
                ui.images[i] = NULL;
            }
        }
        lv_obj_set_width(ui.row, active ? x : 56);
        lv_obj_set_pos(ui.warning, active ? truck_w - 8 : 32, 1);
    }
    if (ui.warned != warning || changed) {
        ui.warned = warning;
        if (warning) {
            lv_obj_move_foreground(ui.warning);
            lv_obj_remove_flag(ui.warning, LV_OBJ_FLAG_HIDDEN);
        } else lv_obj_add_flag(ui.warning, LV_OBJ_FLAG_HIDDEN);
    }
}
void app_waste_ui_night(bool night){if(ui.night!=night){app_waste_ui_close();ui.night=night;}}
void app_waste_ui_reset(void){memset(&ui,0,sizeof ui);}
