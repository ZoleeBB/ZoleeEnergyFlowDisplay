/* Az app_ui.c része: ugyanazok az adatok, formázók és LVGL-lock szabályok.
 * Minden geometria és elemlista az SD JSON-jából jön, nincs sablonazonosító szerinti kódág. */
#include "src/misc/cache/instance/lv_image_cache.h"
#include "app_template_raw.h"
#include "app_theme_restore_policy.h"
#if defined(ESP_PLATFORM) && !defined(APP_TEMPLATE_DESKTOP)
#include "esp_system.h"
#endif
#ifndef APP_TEMPLATE_DESKTOP
#include "esp_attr.h"
#define TEMPLATE_RAM EXT_RAM_BSS_ATTR
#else
#define TEMPLATE_RAM
#endif
LV_FONT_DECLARE(app_font_numbers_48);
LV_FONT_DECLARE(app_font_numbers_96);
typedef struct {
    uint8_t needs;
    const cJSON *spec;lv_obj_t *obj,*detail,*bubble,*dots[4],*axis[3];
    /* Two cubic segments, 96 samples each; drawing and animation share this path. */
    lv_point_precise_t points[193];float segments[192],length;unsigned point_count;double power;float phase,charge_phase[2];int gauge_target;bool gauge_initialized;bool legacy_battery_corner;unsigned battery_branches;
    lv_vector_path_t *flow_path; /* One continuous cubic path shared by glow and body. */
} template_node_t;
static app_template_view_t template_view,template_pending;
static app_ev_charging_t template_ev;
static unsigned template_catalogue_count(void){return s_cfg.cardless_slave ? 1 : template_view.catalogue_count;}
static TEMPLATE_RAM template_node_t template_nodes[96];static unsigned template_node_count;
static lv_image_dsc_t template_images[32];static int64_t template_chart_time;
/* Előre dekódolt, már a megjelenítési méretre hozott képek az SD-ről. */
static lv_image_dsc_t template_raw_images[32];
/* A Nap pálya két kis képe a már betöltött SD-nézethez tartozik. */
static struct {
    template_node_t *node;
    const lv_image_dsc_t *sun, *moon;
    bool daylight;
} solar_journey;
#ifndef APP_TEMPLATE_DESKTOP
static void moon_bind(lv_obj_t *obj);
#endif
static bool template_enter_transition;
static bool template_loading_requested;
static bool template_waiting_for_load;
/* A legutóbb megépített nappali/éjszakai változat; a váltáskori
 * gyorsítótár-ürítéshez kell (lásd template_build). */
static bool template_built_night, template_built_valid;
static void template_opacity(void *obj,int32_t value){opa_if_changed(obj,value,0);}
static bool template_is_active(void){return !s_cfg.cardless_slave && template_view.document!=NULL;}
static bool template_heavy_animation(void){
    return !strcmp(template_view.id,"02-energy-paths")||
           !strcmp(template_view.id,"06-energy-orbit");
}
static const char *ts(const cJSON *o,const char *key){const char *v=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o,key));return v?v:"";}
static int tn(const cJSON *o,const char *key,int fallback){const cJSON *v=cJSON_GetObjectItemCaseSensitive(o,key);return cJSON_IsNumber(v)?v->valueint:fallback;}
static uint32_t tc(const cJSON *o,const char *key,uint32_t fallback){const char *s=ts(o,key);return s[0]=='#'?(uint32_t)strtoul(s+1,NULL,16):fallback;}
static bool template_clock_synced;
#include "app_solar_timeline_ui.inc"
#if LV_USE_SNAPSHOT
#define TEMPLATE_RASTER_BUDGET (6U*1024U*1024U)
typedef struct { unsigned asset;int w,h;lv_draw_buf_t *buffer;lv_image_dsc_t image; } template_raster_t;
static TEMPLATE_RAM template_raster_t template_rasters[64];
static unsigned template_raster_count;static size_t template_raster_bytes;
static const lv_image_dsc_t *template_raster(unsigned asset,int w,int h){
    for(unsigned i=0;i<template_raster_count;i++)if(template_rasters[i].asset==asset&&template_rasters[i].w==w&&template_rasters[i].h==h)return &template_rasters[i].image;
    if(w<=0||h<=0||template_raster_count>=64||(size_t)w*h*4>TEMPLATE_RASTER_BUDGET-template_raster_bytes)return NULL;
    /* Offscreen root: scale once with LVGL's own rasterizer, preserving alpha.
     * Never visible, never modifies the active scene or its z-order. */
    lv_obj_t *root=lv_obj_create(NULL);if(!root)return NULL;
    lv_obj_remove_style_all(root);
    lv_obj_t *canvas=lv_obj_create(root);
    lv_obj_remove_style_all(canvas);lv_obj_set_size(canvas,w,h);lv_obj_set_pos(canvas,0,0);
    lv_obj_t *scratch=lv_image_create(canvas);if(!scratch){lv_obj_delete(root);return NULL;}
    lv_image_set_src(scratch,&template_images[asset]);lv_image_set_pivot(scratch,0,0);
    lv_obj_set_pos(scratch,0,0);
    lv_image_set_scale_x(scratch,w*256/template_view.assets[asset].width);
    lv_image_set_scale_y(scratch,h*256/template_view.assets[asset].height);
    lv_draw_buf_t *buffer=lv_snapshot_take(canvas,LV_COLOR_FORMAT_ARGB8888);
    lv_obj_delete(root);
    if(!buffer)return NULL;
    if(buffer->header.w!=(unsigned)w||buffer->header.h!=(unsigned)h||buffer->data_size>TEMPLATE_RASTER_BUDGET-template_raster_bytes){lv_draw_buf_destroy(buffer);return NULL;}
    template_raster_t *r=&template_rasters[template_raster_count++];
    *r=(template_raster_t){.asset=asset,.w=w,.h=h,.buffer=buffer};lv_draw_buf_to_image(buffer,&r->image);
    template_raster_bytes+=buffer->data_size;
    lv_image_cache_drop(&template_images[asset]);
    return &r->image;
}
#endif
/* Az adott képhez és mérethez tartozó előre dekódolt kép, ha van. */
static const lv_image_dsc_t *template_raw_image(unsigned asset,int w,int h){
    for(unsigned i=0;i<template_view.raw_count;i++){
        const app_template_rawimg_t *raw=&template_view.raws[i];
        if(raw->asset==asset&&raw->width==(unsigned)w&&raw->height==(unsigned)h&&raw->bytes)
            return &template_raw_images[i];
    }
    return NULL;
}
static const lv_image_dsc_t *template_find_image(const char *file,int w,int h){
    for(unsigned i=0;i<template_view.asset_count;i++)if(!strcmp(file,template_view.assets[i].name)){
        /* Dekódolás és méretezés nélkül: a telepítéskor elkészített segédfájl. */
        const lv_image_dsc_t *ready=template_raw_image(i,w,h);
        if(ready)return ready;
#if LV_USE_SNAPSHOT
        if((unsigned)w!=template_view.assets[i].width||(unsigned)h!=template_view.assets[i].height){
            const lv_image_dsc_t *r=template_raster(i,w,h);if(r)return r;
        }
#endif
        return &template_images[i];
    }
    return NULL;
}
static void template_set_image(lv_obj_t *obj,const lv_image_dsc_t *image,int w,int h){
    if(!image || lv_image_get_src(obj)==image)return;
    lv_image_set_src(obj,image);lv_image_set_pivot(obj,0,0);
    lv_image_set_scale_x(obj,w*256/image->header.w);
    lv_image_set_scale_y(obj,h*256/image->header.h);
}
static void template_image(lv_obj_t *obj,const char *file,int w,int h){
    template_set_image(obj,template_find_image(file,w,h),w,h);
}
/* A régi 09-es csomag is megnevezi a másik égitestet a túloldali jelenetben. */
static const lv_image_dsc_t *solar_scene_image(const char *scene){
    const cJSON *layout=cJSON_GetObjectItemCaseSensitive(template_view.document,scene);
    const cJSON *e;
    cJSON_ArrayForEach(e,cJSON_GetObjectItemCaseSensitive(layout,"elements")){
        if(!strcmp(ts(e,"type"),"solar_disc"))
            return template_find_image(ts(e,"file"),tn(e,"w",1),tn(e,"h",1));
    }
    return NULL;
}
static void template_path(template_node_t *node,const cJSON *e){
    lv_point_precise_t control[8];unsigned n=0;const cJSON *pt;
    cJSON_ArrayForEach(pt,cJSON_GetObjectItem(e,"points"))control[n++]=(lv_point_precise_t){tn(pt,"x",0),tn(pt,"y",0)};
    /* A már SD-re másolt Nap pálya v10 is jó geometriát kapjon
     * firmware-frissítés után, sablon ZIP-csere nélkül. */
    if(!strcmp(template_view.id,"09-solar-journey") &&
       tn(template_view.document,"version",0)<11 &&
       !strcmp(ts(e,"type"),"flow") &&
       !strcmp(ts(e,"source"),"battery")){
        node->legacy_battery_corner=true;
        /* A régi flow origója x=1036. Abszolút: 1016 -> 1038 -> 1038. */
        control[0]=(lv_point_precise_t){-20,1};
        control[1]=(lv_point_precise_t){2,1};
        control[2]=(lv_point_precise_t){2,88};
        n=3;
    }
    if(!node->legacy_battery_corner && !strcmp(ts(e,"curve"),"bezier")){
        node->points[node->point_count++]=control[0];
        for(unsigned k=0;k+3<n;k+=3)for(unsigned i=1;i<=96;i++){
            float t=i/96.f,u=1.f-t;
            node->points[node->point_count++]=(lv_point_precise_t){
                u*u*u*control[k].x+3*u*u*t*control[k+1].x+3*u*t*t*control[k+2].x+t*t*t*control[k+3].x,
                u*u*u*control[k].y+3*u*u*t*control[k+1].y+3*u*t*t*control[k+2].y+t*t*t*control[k+3].y};
        }
    }else{memcpy(node->points,control,n*sizeof(*control));node->point_count=n;}
    for(unsigned i=1;i<node->point_count;i++){
        float dx=node->points[i].x-node->points[i-1].x,dy=node->points[i].y-node->points[i-1].y;
        node->segments[i-1]=sqrtf(dx*dx+dy*dy);node->length+=node->segments[i-1];
    }
}
/* A kirajzolt út egyetlen, összefüggő köbös Bézier-stroke; nincsenek
 * egymást fedő, áttetsző rövid szakaszok. A görbe geometria a téma
 * betöltésekor egyszer épül fel, és közös a fényudvarnak és a fővonalnak. */
static uint32_t template_soc_color(const cJSON *spec,double soc){
    if(cJSON_IsTrue(cJSON_GetObjectItem(spec,"soc_four_bands")))
        return soc<30?RED:soc<50?ORANGE:soc<=70?YELLOW:GREEN;
    return battery_color(soc);
}
static void template_flow_draw(lv_event_t *event){
    lv_event_code_t code=lv_event_get_code(event);
    if(code==LV_EVENT_REFR_EXT_DRAW_SIZE){
        lv_event_set_ext_draw_size(event,48);
        return;
    }
    if(code!=LV_EVENT_DRAW_MAIN)return;
    template_node_t *node=lv_event_get_user_data(event);
    if(!node||!node->flow_path)return;
    lv_obj_t *obj=lv_event_get_target(event);
    if(lv_obj_get_style_line_opa(obj,0)==LV_OPA_TRANSP)return;
    lv_draw_vector_dsc_t *dsc=lv_draw_vector_dsc_create(lv_event_get_layer(event));
    if(!dsc)return;
    lv_area_t area;lv_obj_get_coords(obj,&area);
    lv_draw_vector_dsc_translate(dsc,(float)area.x1,(float)area.y1);
    lv_draw_vector_dsc_set_fill_opa(dsc,LV_OPA_TRANSP);
    lv_draw_vector_dsc_set_stroke_color(dsc,lv_obj_get_style_line_color(obj,0));
    lv_draw_vector_dsc_set_stroke_width(dsc,lv_obj_get_style_line_width(obj,0));
    lv_draw_vector_dsc_set_stroke_opa(dsc,lv_obj_get_style_line_opa(obj,0));
    lv_draw_vector_dsc_set_stroke_cap(dsc,LV_VECTOR_STROKE_CAP_ROUND);
    lv_draw_vector_dsc_set_stroke_join(dsc,LV_VECTOR_STROKE_JOIN_ROUND);
    lv_draw_vector_dsc_add_path(dsc,node->flow_path);
    lv_draw_vector(dsc);
    lv_draw_vector_dsc_delete(dsc);
}
static void template_flow_path_create(template_node_t *node){
    if(node->flow_path)return;
    node->flow_path=lv_vector_path_create(LV_VECTOR_PATH_QUALITY_MEDIUM);
    if(!node->flow_path)return;
    const cJSON *pts=cJSON_GetObjectItem(node->spec,"points");
    /* Ugyanaz a valódi kezdőpont a vektoros rajzban és a mozgó pontoknál,
     * beleértve a régi SD-sablon helyreállított akkumulátorútját is. */
    lv_fpoint_t origin={(float)node->points[0].x,(float)node->points[0].y};
    lv_vector_path_move_to(node->flow_path,&origin);
    if(!node->legacy_battery_corner && !strcmp(ts(node->spec,"curve"),"bezier")){
        unsigned count=cJSON_GetArraySize(pts);
        for(unsigned i=1;i+2<count;i+=3){
            lv_fpoint_t p[3];
            for(int k=0;k<3;k++){
                const cJSON *point=cJSON_GetArrayItem(pts,i+k);
                p[k]=(lv_fpoint_t){(float)tn(point,"x",0),(float)tn(point,"y",0)};
            }
            lv_vector_path_cubic_to(node->flow_path,&p[0],&p[1],&p[2]);
        }
    }else{
        for(unsigned i=1;i<node->point_count;i++){
            lv_fpoint_t p={(float)node->points[i].x,(float)node->points[i].y};
            lv_vector_path_line_to(node->flow_path,&p);
        }
    }
}
static void template_flow_release_paths(void){
    for(unsigned i=0;i<template_node_count;i++){
        if(template_nodes[i].flow_path){
            lv_vector_path_delete(template_nodes[i].flow_path);
            template_nodes[i].flow_path=NULL;
        }
    }
}
static lv_obj_t *template_flow_object(lv_obj_t *parent,template_node_t *node,
                                      int x,int y,int w,int h,uint32_t color,int thickness,int opacity){
    template_flow_path_create(node);
    lv_obj_t *obj=lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj,x,y);lv_obj_set_size(obj,w,h);
    lv_obj_add_flag(obj,LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_remove_flag(obj,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(obj,template_flow_draw,LV_EVENT_ALL,node);
    lv_obj_set_style_line_color(obj,c(color),0);
    lv_obj_set_style_line_width(obj,thickness,0);
    lv_obj_set_style_line_opa(obj,opacity,0);
    return obj;
}
/* A stroke átlátszósága kizárólag az 5 s-os adatfrissítéskor változik;
 * a mozgó pontok külön grafikus objektumok. */
static void template_flow_tone(template_node_t *node,uint32_t color,bool active){
    /* A vector stroke egyszer rajzol, ezért nincs alpha-halmozódás
     * a Bézier szakaszok illesztéseinél. */
    const bool thick=tn(node->spec,"radius",3)>=16;
    /* Inaktív útvonal: a szín felismerhető marad (28–34% opacity),
     * de az aktív, változatlan 70–78%-os stroke lényegesen erősebb. */
    /* Egyes sablonok világosabb inaktív útvonalat igényelnek, a többi
     * megjelenítés változatlan alapértékeket használ. */
    const int main_opacity=active?
        tn(node->spec,"active_opacity",thick?178:200):
        tn(node->spec,"inactive_opacity",thick?72:86);
    const int glow_opacity=active?37:tn(node->spec,"inactive_glow_opacity",16);
    if(node->obj){
        style_color_if_changed(node->obj,LV_STYLE_LINE_COLOR,c(color),0);
        style_number_if_changed(node->obj,LV_STYLE_LINE_OPA,main_opacity,0);
    }
    if(node->detail){
        style_color_if_changed(node->detail,LV_STYLE_LINE_COLOR,c(color),0);
        style_number_if_changed(node->detail,LV_STYLE_LINE_OPA,glow_opacity,0);
    }
}
static const lv_font_t *tf(int size){return size==96?&app_font_numbers_96:size==48?&app_font_numbers_48:size==28?APP_FONT_28:size==20?APP_FONT_20:size==16?APP_FONT_16:APP_FONT_12;}
/* A sablon betöltésekor oldjuk fel a mértékek függőségeit. A rajzolási
 * ciklusban már csak bitmaszkot vizsgálunk, a statikus kísérőfeliratokon is. */
enum { NEED_GRID=1, NEED_HOME=2, NEED_BAT=4, NEED_POWER=8, NEED_SOC=16, NEED_TEMP=32, NEED_SPLIT=64 };

static uint8_t template_needs(const char *key)
{
    if (!*key) return 0;
    if (!strcmp(key,"battery_temp")) return NEED_BAT | NEED_TEMP;
    if (!strcmp(key,"installed") || !strcmp(key,"battery_capacity")) return NEED_BAT;
    if (!strcmp(key,"soc") || !strcmp(key,"battery_energy") || !strcmp(key,"battery_summary"))
        return NEED_BAT | NEED_SOC;
    if (!strncmp(key,"battery_diag_",13) || !strcmp(key,"battery_eta"))
        return NEED_BAT | NEED_POWER | NEED_SOC;
    if (!strncmp(key,"battery_home",12) || !strncmp(key,"pv_stored",9))
        return NEED_BAT | NEED_SPLIT;
    if (!strncmp(key,"battery",7) || !strcmp(key,"charge_today") || !strcmp(key,"discharge_today"))
        return NEED_BAT | NEED_POWER;
    if (!strncmp(key,"grid_home",9) || !strncmp(key,"pv_home",7) || !strncmp(key,"pv_load",7) ||
        !strncmp(key,"pv_export",9) || !strncmp(key,"self_",5) || !strcmp(key,"split"))
        return NEED_SPLIT;
    if (!strncmp(key,"savings",7) || !strcmp(key,"solar_savings_day")) return NEED_GRID | NEED_SPLIT;
    if (!strncmp(key,"grid",4) || !strncmp(key,"import",6) || !strncmp(key,"export",6) ||
        !strncmp(key,"purchase_",9) || !strncmp(key,"revenue_",8) || !strncmp(key,"net_",4))
        return NEED_GRID;
    if (!strcmp(key,"home") || !strncmp(key,"consumption",11)) return NEED_HOME;
    return 0;
}

static uint8_t template_node_needs(const cJSON *element)
{
    uint8_t needs = template_needs(ts(element,"source")) | template_needs(ts(element,"requires")) |
                    template_needs(ts(element,"power_scale"));
    /* A korábban telepített SD-s témákban még nincs requires attribútum. */
    const char *text = ts(element,"text");
    if (!strcmp(ts(element,"file"),"battery_temp.png") || !strcmp(text,"Akku hőfok") ||
        !strcmp(text,"Akku hőmérséklet")) needs |= NEED_BAT | NEED_TEMP;
    return needs;
}

static double template_value(const char *source,const app_energy_sample_t *s,const app_stats_snapshot_t *st){
    app_energy_split_t split=app_energy_split(s->power_pv_kw,s->power_full_kw,s->power_bat_kw);
#define V(key,value) if(!strcmp(source,key))return value
    V("solar_savings_day",(st->totals.pv_home_kwh+st->totals.pv_stored_kwh)*s_cfg.energy.electricity_purchase_price+st->totals.grid_export_kwh*s_cfg.energy.feed_in_price);
    V("solar_value_today",st->totals.production_kwh*s_cfg.energy.electricity_purchase_price);
    V("battery_summary",s_cfg.energy.battery_capacity_kwh);
    V("battery_capacity",s_cfg.energy.battery_capacity_kwh);
    V("battery_energy",s_cfg.energy.battery_capacity_kwh>0?s_cfg.energy.battery_capacity_kwh*s->soc_bat_pct/100.:0);
    V("sun_azimuth",s->sun_azimuth_deg);V("sun_altitude",s->sun_altitude_deg);
    V("sunrise",s->sunrise_minute);V("sunset",s->sunset_minute);
    V("ev_charging",template_ev.valid?template_ev.power_kw:0);
    V("ev_charging_today",st->ev_charging_today_kwh);
    V("ev_charging_solar",st->ev_charging_today_kwh>=.001?
      100.*fmin(1.,st->ev_charging_solar_today_kwh/st->ev_charging_today_kwh):0);
    V("pv",s->power_pv_kw);V("home",s->power_full_kw);V("grid",s->power_grid_kw);V("battery",s->power_bat_kw);
    V("humidity", s->relative_humidity_pct);
    V("soc",s->soc_bat_pct);V("battery_temp",s->battery_temperature_c);V("temperature",s->temperature_c);V("wind",s->wind_speed_kmh);
    V("production_today",st->totals.production_kwh);V("consumption_today",st->totals.consumption_kwh);
    V("import_today",st->totals.grid_import_kwh);V("export_today",st->totals.grid_export_kwh);
    V("charge_today",st->totals.battery_charge_kwh);V("discharge_today",st->totals.battery_discharge_kwh);
    app_stats_metrics_t metrics=app_stats_metrics(&st->totals,&s_cfg.energy);
    app_stats_metrics_t month=app_stats_metrics(&s_month_period.totals,&s_cfg.energy);
    V("self_sufficiency_pct",metrics.self_sufficiency_pct);V("self_consumption_pct",metrics.self_consumption_pct);
    V("pv_home_today",st->totals.pv_home_kwh);V("pv_export_today",st->totals.pv_export_kwh);V("pv_stored_today",st->totals.pv_stored_kwh);
    V("grid_home_today",st->totals.grid_home_kwh);V("battery_home_today",st->totals.battery_home_kwh);
    V("pv_home_pct",st->totals.production_kwh>0?100*st->totals.pv_home_kwh/st->totals.production_kwh:0);
    V("pv_export_pct",st->totals.production_kwh>0?100*st->totals.pv_export_kwh/st->totals.production_kwh:0);
    V("pv_stored_pct",st->totals.production_kwh>0?100*st->totals.pv_stored_kwh/st->totals.production_kwh:0);
    V("pv_load_pct",st->totals.consumption_kwh>0?100*st->totals.pv_home_kwh/st->totals.consumption_kwh:0);
    V("grid_home_pct",st->totals.consumption_kwh>0?100*st->totals.grid_home_kwh/st->totals.consumption_kwh:0);
    V("battery_home_pct",st->totals.consumption_kwh>0?100*st->totals.battery_home_kwh/st->totals.consumption_kwh:0);
    V("grid_net_today",st->totals.grid_import_kwh-st->totals.grid_export_kwh);
    V("battery_net_today",st->totals.battery_discharge_kwh-st->totals.battery_charge_kwh);
    V("purchase_day",metrics.purchase_cost);V("revenue_day",metrics.export_revenue);V("savings_day",metrics.savings);V("net_day",metrics.net_cost);
    V("purchase_month",month.purchase_cost);V("revenue_month",month.export_revenue);V("savings_month",month.savings);V("net_month",month.net_cost);
    V("pv_home",split.pv_home);V("pv_export",split.pv_export);V("pv_stored",split.pv_stored);
#undef V
    return 0;
}
#include "app_battery_diagnostics_ui.inc"

static void template_text(char out[128],const char *source,const app_energy_sample_t *s,const app_stats_snapshot_t *st){
    time_t now=time(NULL);struct tm tmv;localtime_r(&now,&tmv);
    if (!strcmp(source, "ev_charging") && !template_ev.valid)
    {
        snprintf(out, 128, "%s", tr("Nincs adat", "No data"));
        return;
    }
    if (!strncmp(source, "battery_diag_", 13) || !strcmp(source, "battery_eta")) {
        template_battery_text(out, source, s, st);
        return;
    }
    if(!strcmp(source,"weather_label")){
        static const char *const hu_weather[]={"Derült égbolt","Változóan felhős","Felhős","Eső","Havazás","Éjszaka"};
        static const char *const en_weather[]={"Sunny","Partly cloudy","Cloudy","Rain","Snow","Night"};
        int kind=(int)weather_kind(s);
        if(!weather_available(s)||kind<0||kind>=6)snprintf(out,128,"%s",tr("Nincs időjárásadat","No weather data"));
        else snprintf(out,128,"%s",hu()?hu_weather[kind]:en_weather[kind]);
        return;
    }
    if(!strcmp(source,"battery_summary")){
        double cap=s_cfg.energy.battery_capacity_kwh;
        if(cap<=0){snprintf(out,128,"—");return;}
        char energy[24],capacity[24];
        fmt_dec(energy,sizeof(energy),cap*s->soc_bat_pct/100.,1);
        fmt_dec(capacity,sizeof(capacity),cap,cap==floor(cap)?0:1);
        snprintf(out,128,"%s / %s kWh",energy,capacity);
        return;
    }
    if(strstr(source,"_yesterday_pct")){
        const app_energy_totals_t *today=&st->comparison_today_totals;
        const app_energy_totals_t *yesterday=&st->comparison_yesterday_totals;
        if(!st->comparison_ready){snprintf(out,128,"—");return;}
        /* Két nap kizárólag azonos, ténylegesen megmért ötperces
         * időablakaiból; a hiányos lefedettséget ~ jelöli. */
        double t=0,y=0;
        if(!strcmp(source,"production_yesterday_pct")){t=today->production_kwh;y=yesterday->production_kwh;}
        else if(!strcmp(source,"production_value_yesterday_pct")){
            t=today->production_kwh*s_cfg.energy.electricity_purchase_price;
            y=yesterday->production_kwh*s_cfg.energy.electricity_purchase_price;
        }else if(!strcmp(source,"consumption_yesterday_pct")){t=today->consumption_kwh;y=yesterday->consumption_kwh;}
        else if(!strcmp(source,"export_yesterday_pct")){t=today->grid_export_kwh;y=yesterday->grid_export_kwh;}
        else if(!strcmp(source,"savings_yesterday_pct")){
            t=(today->pv_home_kwh+today->pv_stored_kwh)*s_cfg.energy.electricity_purchase_price+today->grid_export_kwh*s_cfg.energy.feed_in_price;
            y=(yesterday->pv_home_kwh+yesterday->pv_stored_kwh)*s_cfg.energy.electricity_purchase_price+yesterday->grid_export_kwh*s_cfg.energy.feed_in_price;
        }
        fmt_compared(out,128,t,y,st->yesterday_comparison_partial);
        return;
    }
    if(!strcmp(source,"sun_direction")){
        static const char *const hu_dirs[]={"É","ÉK","K","DK","D","DNy","Ny","ÉNy"};
        static const char *const en_dirs[]={"N","NE","E","SE","S","SW","W","NW"};
        int index=(int)floor((s->sun_azimuth_deg+22.5)/45.)%8;
        snprintf(out,128,"%s",s->sun_position_valid?(hu()?hu_dirs[index]:en_dirs[index]):"-");return;
    }
    if(!strcmp(source,"sunrise")||!strcmp(source,"sunset")){
        int m=!strcmp(source,"sunrise")?s->sunrise_minute:s->sunset_minute;
        if(s->sun_position_valid)snprintf(out,128,"%02d:%02d",m/60,m%60);
        else snprintf(out,128,"-");
        return;
    }
    if(!strcmp(source,"clock")){strftime(out,128,"%H:%M",&tmv);return;}
    if(!strcmp(source,"date")){strftime(out,128,hu()?"%Y.%m.%d.":"%Y-%m-%d",&tmv);return;}
    if (!strcmp(source, "status")) {
        const char *text = s->status == 1 ? tr("Normál működés", "Normal operation")
                         : s->status == 2 ? tr("Felkészülés áramszünetre", "Preparing for outage")
                         : s->status == 3 ? tr("Szigetüzem", "Island mode")
                         : s->status == 5 ? tr("Hálózat újra elérhető", "Grid available again")
                                          : tr("Rendszerhiba", "System error");
        snprintf(out, 128, "%s", text);
        return;
    }
    /* A mai autótöltés napelemes aránya; töltés nélkül nincs értelmezhető arány. */
    if (!strcmp(source, "ev_charging_solar"))
    {
        if (st->ev_charging_today_kwh < .001)
        {
            snprintf(out, 128, "%s", tr("Ebből napelem: –", "From solar: –"));
            return;
        }
        char number[32];
        fmt_dec(number, sizeof(number), template_value(source, s, st), 0);
        snprintf(out, 128, "%s %s %%", tr("Ebből napelem:", "From solar:"), number);
        return;
    }
    /* Kártyacím az áramlás iránya szerint; nyugalomban az általános név. */
    if (!strcmp(source, "grid_title"))
    {
        snprintf(out, 128, "%s",
                 fabs(s->power_grid_kw) < .001 ? tr("Hálózat", "Grid") :
                 s->power_grid_kw < 0 ? tr("Hálózati visszatáplálás", "Grid export") :
                                        tr("Hálózati vételezés", "Grid import"));
        return;
    }
    if(!strcmp(source,"grid_direction")){snprintf(out,128,"%s",fabs(s->power_grid_kw)<.001?tr("Nincs áramlás","Idle"):s->power_grid_kw<0?tr("Visszatáplálás","Export"):tr("Vételezés","Import"));return;}
    if(!strcmp(source,"battery_direction")){snprintf(out,128,"%s",s->power_bat_kw<0?tr("Töltés","Charging"):s->power_bat_kw>0?tr("Leadás","Discharging"):tr("Készenlét","Idle"));return;}
    double v=template_value(source,s,st);
    if(!strcmp(source,"solar_value_today")||!strcmp(source,"solar_savings_day")){
        snprintf(out,128,"%.0f %s",v,s_cfg.project.currency);return;
    }
    char value[64];fmt_dec(value,sizeof(value),v,(!strcmp(source,"soc") || !strcmp(source,"humidity"))?0:1);
    const char *unit="kW";
    if(strstr(source,"_pct"))unit="%";
    else if(strstr(source,"_day")||strstr(source,"_month")||!strcmp(source,"solar_value_today"))unit=s_cfg.project.currency;
    else if(strstr(source,"_today"))unit="kWh";
    else if(!strcmp(source,"soc") || !strcmp(source,"humidity"))unit="%";
    else if(!strcmp(source,"sun_altitude")||!strcmp(source,"sun_azimuth"))unit="°";
    else if(!strcmp(source,"battery_capacity")||!strcmp(source,"battery_energy"))unit="kWh";
    else if(!strcmp(source,"temperature")||!strcmp(source,"battery_temp"))unit="°C";
    else if(!strcmp(source,"wind")){fmt_dec(value,sizeof(value),v,0);unit="km/h";}
    else{fmt_power(out,128,v);return;}
    snprintf(out,128,"%s %s",value,unit);
}
/*
 * Lapozási kérés. A katalóguszárat az SD-olvasás percekig is foglalhatja,
 * ezért a nem teljesülő kérés nem vész el: a runtime a következő körben
 * pótolja. Előjeles összeg, így az oda-vissza húzás kioltja egymást.
 */
static int template_step_queue;
static void template_step_request(int direction)
{
    if (!app_templates_step_available(direction, s_animation_sample.sun_position_valid))
    {
        if (template_step_queue > -8 && template_step_queue < 8)
            template_step_queue += direction;
    }
    template_loading_requested = true;
}
/* A runtime taskból: az elhalasztott lapozás pótlása. */
static void template_step_retry(void)
{
    while (template_step_queue)
    {
        int direction = template_step_queue > 0 ? 1 : -1;
        if (!app_templates_step_available(direction, s_animation_sample.sun_position_valid))
            return;
        template_step_queue -= direction;
        template_loading_requested = true;
    }
}
/* Az input kapja a gesztust, nem az újraépülő objektumfa. Így kép,
 * asszisztens és lezárt buborékolás sem nyelheti el a navigációt. */
static void template_gesture(lv_event_t *event)
{
    (void)event;
    /* Türelmi idő alatt változatlan képet tartunk, navigáció és lapozás
     * nem indíthat SD-betöltést. */
    if (loxone_display_is_held()) return;
    /* Betöltés közben csak a lapozás él: a kérést a runtime dolgozza fel,
     * így a gyors, egymás utáni húzások nem vesznek el. */
    bool loading = s_view == VIEW_THEME_LOADING;
    if (s_pair_pad || (!loading && s_view != VIEW_DASHBOARD && s_view != VIEW_HOME &&
                       s_view != VIEW_HOME_SETUP && s_view != VIEW_ENERGY_DISABLED)) return;
    lv_indev_t *input = lv_indev_active();
    if (!input) return;
    lv_dir_t direction = lv_indev_get_gesture_dir(input);
    if (loading)
    {
        if (s_cfg.cardless_slave || (direction != LV_DIR_LEFT && direction != LV_DIR_RIGHT))
            return;
        template_step_request(direction == LV_DIR_LEFT ? 1 : -1);
        runtime_wake();
        lv_indev_wait_release(input);
        return;
    }
    if (s_cfg.energy_flow_disabled && direction == LV_DIR_TOP)
        s_diagnostics_requested = true;
    else if (s_cfg.energy_flow_disabled && !home_is_open())
        return;
    else if (s_view == VIEW_ENERGY_DISABLED)
        return;
    else if (home_is_open())
        home_gesture(direction);
    else if (s_diagnostics_requested)
        return;
    else if (direction == LV_DIR_TOP)
        s_diagnostics_requested = true;
    else if (direction == LV_DIR_BOTTOM)
        home_cards_requested();
    else if (!s_cfg.cardless_slave && (direction == LV_DIR_LEFT || direction == LV_DIR_RIGHT))
        template_step_request(direction == LV_DIR_LEFT ? 1 : -1);
    else
        return;
    /* Az elfogadott navigációs kérést a runtime task azonnal feldolgozza. */
    runtime_wake();
    /* A gesztusnak indult érintésből nem lehet vezérlőgomb-kattintás. */
    lv_indev_wait_release(input);
}
static void navigation_bind_inputs(void)
{
    lv_display_t *display = lv_obj_get_display(s_screen);
    for (lv_indev_t *input = lv_indev_get_next(NULL); input; input = lv_indev_get_next(input))
    {
        if (lv_indev_get_type(input) != LV_INDEV_TYPE_POINTER || lv_indev_get_display(input) != display)
            continue;
        bool bound = false;
        for (uint32_t i = 0; i < lv_indev_get_event_count(input); i++)
        {
            if (lv_event_dsc_get_cb(lv_indev_get_event_dsc(input, i)) == template_gesture)
            {
                bound = true;
                break;
            }
        }
        if (!bound)
        {
            /* Az IRQ-k között az adapter a legutóbbi koordinátát ismétli.
             * Az alap 3 px/minta küszöb az ilyen álló mintáknál törölné
             * a húzás összegét. A távolságküszöb megmarad (50 px), így
             * kis remegés nem lapoz, de a lassú húzás sem vész el. */
            lv_indev_set_gesture_min_velocity(input, 0);
            lv_indev_add_event_cb(input, template_gesture, LV_EVENT_GESTURE, NULL);
        }
    }
}
static void template_release_cache(void){
    memset(&solar_journey,0,sizeof(solar_journey));
    template_flow_release_paths();
#if LV_USE_SNAPSHOT
    for(unsigned i=0;i<template_raster_count;i++){lv_image_cache_drop(&template_rasters[i].image);lv_draw_buf_destroy(template_rasters[i].buffer);}
    memset(template_rasters,0,sizeof(template_rasters));template_raster_count=0;template_raster_bytes=0;
#endif
    for(unsigned i=0;i<template_view.asset_count;i++)lv_image_cache_drop(&template_images[i]);
    for(unsigned i=0;i<template_view.raw_count;i++)lv_image_cache_drop(&template_raw_images[i]);
}
/*
 * Témaváltás fázisidői. Az asztali mérés (ZOLEE_THEME_SWITCH_BENCH) nem mutatja
 * meg a valódi SD- és dekódolási időt, ezért a kijelző váltásonként egyetlen
 * naplósorban összegzi: betöltőkép (benne a kötelező 85 ms), SD-olvasás és
 * ellenőrzés, régi téma cseréje, LVGL-felépítés és az első kész képkocka
 * (ebben fut a háttér PNG-dekódolása). Csak néhány időbélyeg és egy log sor
 * váltásonként, a 200 ms-os körben nincs többletmunka.
 */
typedef struct
{
    bool active, frame_pending;
    int64_t started_us, loading_us, load_us, apply_us, build_us, build_done_us;
    char id[33];
} template_switch_timing_t;
static template_switch_timing_t template_switch;
static void template_switch_begin(void)
{
    if (template_switch.active)
        return;
    memset(&template_switch, 0, sizeof(template_switch));
    template_switch.active = true;
    template_switch.started_us = esp_timer_get_time();
}
/* A kész képkockát az LVGL frissítés-vége eseménye jelzi (app_ui.c). */
static void template_switch_frame_presented(int64_t now)
{
    if (!template_switch.active || !template_switch.frame_pending)
        return;
    int64_t first_frame = now - template_switch.build_done_us;
    if (first_frame < 0)
        first_frame = 0;
    long long loading_ms = template_switch.loading_us / 1000;
    long long load_ms = template_switch.load_us / 1000;
    long long apply_ms = template_switch.apply_us / 1000;
    long long build_ms = template_switch.build_us / 1000;
    long long frame_ms = first_frame / 1000;
    long long total_ms = (now - template_switch.started_us) / 1000;
    ESP_LOGI("app_ui",
             "Témaváltás %s: betöltőkép %lld ms, SD %lld ms, csere %lld ms, "
             "felépítés %lld ms, első képkocka %lld ms, összesen %lld ms",
             template_switch.id, loading_ms, load_ms, apply_ms, build_ms, frame_ms, total_ms);
    /* Soros konzol nélkül is olvasható: a webes eseménynaplóba is bekerül. */
    app_events_add(APP_EVENT_INFO,
                   "Témaváltás %s: kép %lld, SD %lld, csere %lld, felépítés %lld, "
                   "1. képkocka %lld, összesen %lld ms",
                   template_switch.id, loading_ms, load_ms, apply_ms, build_ms, frame_ms, total_ms);
    template_switch.frame_pending = false;
    template_switch.active = false;
}
/* A következő képkockára az SD és képfeldolgozás előtt fekete oldal kerül. */
static void template_loading_screen(void){
    clear();
    bg_color_if_changed(s_screen,c(0x000000),0);
    lv_obj_set_style_bg_grad_dir(s_screen,LV_GRAD_DIR_NONE,0);
    /* A betűkészlet nem tartalmaz minden Unicode jelet: három ASCII pont. */
    lv_obj_t *label=lbl(s_screen,tr("Adatok és grafikai elemek betöltése...","Loading data and graphics..."),
                         0,339,APP_FONT_28,0xFFFFFF);
    lv_obj_set_width(label,W);
    lv_obj_set_style_text_align(label,LV_TEXT_ALIGN_CENTER,0);
    /* A forgó kör a felirat alatt külön objektum, nem hiányzó betű. */
    lv_obj_t *spinner=lv_spinner_create(s_screen);
    lv_obj_set_size(spinner,52,52);
    lv_obj_set_pos(spinner,(W-52)/2,421);
    lv_spinner_set_anim_params(spinner,900,90);
    lv_obj_set_style_arc_width(spinner,5,LV_PART_MAIN);
    lv_obj_set_style_arc_width(spinner,5,LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(spinner,c(0x303A40),LV_PART_MAIN);
    lv_obj_set_style_arc_color(spinner,c(0x63E0A4),LV_PART_INDICATOR);
    lv_obj_remove_flag(spinner,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
    s_view=VIEW_THEME_LOADING;
    s_loading_frame_presented = false;
    lv_timer_ready(lv_display_get_refr_timer(lv_obj_get_display(s_screen)));
}
/* A 6 másodperces sikertelen szakaszokat a közös, determinisztikus
 * szabály számolja. Katalóguszár és LVGL-lock nélkül fut; a fallback
 * kizárólag a beépített nézet pillanatnyi kiválasztását kéri. */
static app_theme_restore_policy_t template_loading_policy;
static bool template_fallback_logged;
static unsigned template_fallback_timeouts;
static void template_loading_watchdog(void)
{
    bool loading = s_view == VIEW_THEME_LOADING;
    if (!loading) {
        template_fallback_logged = false;
        template_fallback_timeouts = 0;
    }
    /* Ha a betöltés csak sorban áll a katalógus- vagy tárzárért, az nem
     * beragadás: ilyenkor várunk, nem váltunk tartalék nézetre. */
    app_theme_restore_action_t action = app_theme_restore_tick(
        &template_loading_policy, loading, app_templates_load_blocked(),
        esp_timer_get_time());
    if (action == APP_THEME_RESTORE_WAIT) return;
    ESP_LOGW("app_ui", "Témabetöltés időkorlát: %u. szakasz, pending=%u, active=%u, frame=%d",
             template_loading_policy.retries, template_pending.generation,
             template_view.generation, (int)s_loading_frame_presented);
    if (action == APP_THEME_RESTORE_FALLBACK) {
        /* A már kiválasztott beépített nézetnek is van végső időkorlátja.
         * Csak tartós beragadásra, OTA és SD-fájlművelet nélkül indítunk
         * kontrolláltan újra. A tároló zárját a reboot kezdetéig megtartjuk. */
        if (template_fallback_logged && ++template_fallback_timeouts >= 5) {
#if defined(ESP_PLATFORM) && !defined(APP_TEMPLATE_DESKTOP)
            if (app_ota_try_begin_operation()) {
                if (app_storage_try_lock()) {
                    ESP_LOGE("app_ui", "A beépített Rendszer téma is elakadt; újraindítás");
                    esp_restart();
                    app_storage_unlock(); /* esp_restart normál esetben nem tér vissza */
                }
                app_ota_end_operation();
            }
#endif
        }
        if (app_templates_try_temporary_builtin()) {
            if (!template_fallback_logged) {
                ESP_LOGW("app_ui", "Témabetöltés: ideiglenes Rendszer nézet (mentett téma változatlan)");
                app_events_add(APP_EVENT_WARNING, "Témabetöltési hiba: ideiglenes Rendszer nézet.");
                template_fallback_logged = true;
                template_fallback_timeouts = 0;
            }
        } else {
            ESP_LOGW("app_ui", "Témabetöltés: katalógus foglalt, nem blokkoló újrapróbálás");
        }
    }
    /* Az előtöltött adatok nem kerültek LVGL objektumba; újrapróbálás előtt
     * felszabadíthatók. A generáció megőrzi az elmaradt betöltés tényét. */
    app_templates_view_free(&template_pending);
    template_pending.generation = template_view.generation;
    template_waiting_for_load = false;
    template_loading_requested = true;
    memset(&template_switch, 0, sizeof(template_switch));
}
/* A fizikai panelt kizárólag az adapter saját LVGL-feladata flusholja:
 * a 0.6.4-es adapter az ISR-ből ennek a tasknak küld pufferértesítést.
 * A runtime másik taskból lv_refr_now-val holtpontot okozhatna. A kész
 * frame visszajelzésére lock NÉLKÜL várunk, határidő után később próbáljuk újra. */
static bool template_loading_wait(void)
{
    for (unsigned elapsed = 0; elapsed < 1000; elapsed += 10)
    {
#ifdef APP_TEMPLATE_DESKTOP
        /* Desktopon nincs adapter task; a szimulátor egyetlen szálon fut. */
        if (bsp_display_lock(20) == ESP_OK)
        {
            if (!s_loading_frame_presented) lv_refr_now(lv_obj_get_display(s_screen));
            bsp_display_unlock();
        }
#endif
        /* A jelzőbit illékony, és az adapter flush-visszajelzése állítja: a
         * zár felvétele nélkül is biztonságosan olvasható. A korábbi 20 ms-os
         * próbálkozások váltásonként több adapter-hibasort írtak a naplóba. */
        if (s_loading_frame_presented)
        {
            vTaskDelay(pdMS_TO_TICKS(85));
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return false;
}
/* Minden kiválasztási út (web, lapozás, aktív csomag frissítése) ugyanitt
 * kap látható képkockát az SD I/O előtt. A katalóguslekérdezés csak lockol. */
static bool template_loading_frame(void){
    if (s_cfg.cardless_slave) return true;
    /* Minden runtime körben fut, akkor is, ha a betöltőképocka nem készült el. */
    template_step_retry();
    template_loading_watchdog();
    bool selection_changed = app_templates_has_pending(template_pending.generation);
    if(!template_loading_requested && !selection_changed)return true;
    template_switch_begin();
    int64_t loading_started=esp_timer_get_time();
    if(bsp_display_lock(-1)!=ESP_OK)return false;
    /* Foglalt SD mellett a meglévő spinner folytatódjon, ne épüljön újra. */
    bool entering = s_view != VIEW_THEME_LOADING;
    if(entering)
        template_loading_screen();
    bool replacing = selection_changed && template_view.document;
    if(entering || replacing){
        template_release_cache();
        template_built_valid=false;
    }
    if(replacing){
        /* Az LVGL-objektumok és a képcache már elengedték a forrásokat.
         * A 09-es két RAW háttere önmagában 6 MB: ne foglalja az előző
         * teljes SD-csomag a PSRAM-ot az új beolvasásakor. Azonos generációjú
         * újrarajzolásnál viszont a csomag megmarad, nincs SD-olvasás. */
        unsigned previous_generation = template_view.generation;
        app_templates_view_free(&template_view);
        template_view.generation = previous_generation;
        template_node_count = 0;
    }
    bsp_display_unlock();
    if (!template_loading_wait()){
        template_switch.loading_us+=esp_timer_get_time()-loading_started;
        return false;
    }
    template_switch.loading_us+=esp_timer_get_time()-loading_started;
    template_loading_requested=false;
    template_waiting_for_load=selection_changed || app_templates_has_pending(template_pending.generation);
    return true;
}
static void template_prepare(void){
    if (s_cfg.cardless_slave) return;
    /* Nem a grafikus lock alatt olvasunk SD-t és dekódolunk ellenőrzéshez. */
    if(template_pending.document)return;
    if (template_view.document) {
        /* A webes kiválasztás a betöltőkép ellenőrzése óta is változhatott.
         * A katalógus vizsgálata nem olvas új képeket az aktív csomag mellé. */
        if (!app_templates_service_selection(template_view.generation)) return;
        if (!template_loading_frame() || template_view.document) return;
    }
    int64_t load_started=esp_timer_get_time();
    if(app_templates_load_pending(&template_pending)){
        template_waiting_for_load=false;
        template_switch.load_us+=esp_timer_get_time()-load_started;
    }
}
static void template_apply(void){
    if (s_cfg.cardless_slave) return;
    if(template_pending.generation==template_view.generation)return;
    int64_t apply_started=esp_timer_get_time();
    template_enter_transition=s_dash_created&&s_view==VIEW_DASHBOARD;
    clear();template_release_cache();app_templates_view_free(&template_view);
    template_built_valid=false;
    template_view=template_pending;memset(&template_pending,0,sizeof(template_pending));template_pending.generation=template_view.generation;
    for(unsigned i=0;i<template_view.asset_count;i++){
        app_template_asset_t *a=&template_view.assets[i];
        template_images[i]=(lv_image_dsc_t){.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RAW_ALPHA,.w=a->width,.h=a->height},.data_size=a->size,.data=a->bytes};
    }
    memset(template_raw_images,0,sizeof(template_raw_images));
    for(unsigned i=0;i<template_view.raw_count;i++){
        const app_template_rawimg_t *raw=&template_view.raws[i];
        /* RGB565A8: a színsík után közvetlenül az alfa sík következik. */
        size_t pixels=(size_t)raw->stride*raw->height;
        if(raw->format==APP_TEMPLATE_RAW_RGB565A8)pixels+=(size_t)raw->width*raw->height;
        template_raw_images[i]=(lv_image_dsc_t){
            .header={.magic=LV_IMAGE_HEADER_MAGIC,
                     .cf=raw->format==APP_TEMPLATE_RAW_RGB565A8?LV_COLOR_FORMAT_RGB565A8:LV_COLOR_FORMAT_RGB565,
                     .w=raw->width,.h=raw->height,.stride=raw->stride},
            .data_size=(uint32_t)pixels,.data=raw->bytes+APP_TEMPLATE_RAW_HEADER};
    }
    template_switch.apply_us+=esp_timer_get_time()-apply_started;
    snprintf(template_switch.id,sizeof(template_switch.id),"%s",template_view.id);
}
/* A mozgó égitestek és az energiautak nem fedhetik el az állapotjelzést. */
static void template_status_front(void)
{
    for (unsigned j = 0; j < template_node_count; j++)
    {
        template_node_t *node = &template_nodes[j];
        if (!node->bubble)
            continue;
        lv_obj_move_foreground(node->bubble);
        if (node->detail)
            lv_obj_move_foreground(node->detail);
        lv_obj_move_foreground(node->obj);
    }
}
/* A közös ikonréteg a régi SD-csomagokban is működik. Az új témák megadhatnak
 * saját pozíciót és egyenként tetszőleges PNG-t. */
static void template_waste_bind(bool night)
{
    int x = 32, y = 60;
    const char *id = template_view.id;
    const char *subtitle = NULL;
    /* A teljes, öt ikonból álló 208×38-as sor minden gyári témán külön
     * helyet kap. Az alcímek megmaradnak, a régi SD-csomagok is működnek. */
    static const struct { const char *id; int x, y; } positions[] = {
        {"01-live-home", 32, 57},
        {"02-energy-paths", 32, 86},
        {"03-instruments", 32, 90},
        {"04-daily-balance", 32, 82},
        {"05-calm-home", 138, 25},
        {"06-energy-orbit", 40, 80},
        {"07-energy-ledger", 32, 86},
        {"08-statistics", 32, 59},
        {"09-solar-journey", 31, 94},
        {"10-battery-diagnostics", 370, 26},
        {"11-electric-car", 40, 104},
    };
    for (unsigned i = 0; i < sizeof(positions) / sizeof(positions[0]); ++i)
        if (!strcmp(id, positions[i].id))
        {
            x = positions[i].x;
            y = positions[i].y;
            break;
        }
    const cJSON *scene=cJSON_GetObjectItem(template_view.document,night?"dark":"light");
    const cJSON *waste=cJSON_GetObjectItemCaseSensitive(scene,"waste_calendar");
    if(waste){x=tn(waste,"x",x);y=tn(waste,"y",y);subtitle=ts(waste,"replace_label");}
    lv_obj_t *replace=NULL,*shadow=NULL;
    if(subtitle&&*subtitle)
        for(unsigned i=0;i<template_node_count;i++)
            if(!strcmp(ts(template_nodes[i].spec,"type"),"label") &&
               !strcmp(ts(template_nodes[i].spec,"text"),subtitle)){
                replace=template_nodes[i].obj;shadow=template_nodes[i].detail;break;
            }
    const char *keys[]={"truck","inactive","mixed","recycling","green","tree","paper","plastic_metal","glass","bio"};
    const unsigned widths[]={56,36,32,32,32,32,32,32,32,32}, heights[]={36,24,36,36,36,36,36,36,36,36};
    const cJSON *icons=cJSON_GetObjectItemCaseSensitive(waste,"icons");
    const lv_image_dsc_t *overrides[APP_WASTE_UI_ICONS]={0};
    for(unsigned i=0;i<APP_WASTE_UI_ICONS;i++){
        const char *file=ts(icons,keys[i]);
        if(file&&*file)overrides[i]=template_find_image(file,widths[i],heights[i]);
    }
    app_waste_ui_bind(s_dash,s_screen,x,y,night,!strcmp(s_cfg.project.language,"hu"),false,overrides,replace,shadow);
}

/* A háttérbe rajzolt oszlopokhoz a régi SD-csomagokkal is működő
 * gyári koordináták tartoznak. Egy új téma megadhat explicit grid_hotspotot. */
static void template_grid_current_bind(const cJSON *scene, bool night)
{
    if (s_cfg.data_recept_mode != APP_DATA_LOXONE || s_cfg.energy_flow_disabled)
        return;
    const cJSON *area = cJSON_GetObjectItemCaseSensitive(scene, "grid_hotspot");
    if (area)
    {
        grid_current_bind(s_dash, tn(area, "x", 0), tn(area, "y", 0),
                          tn(area, "w", 0), tn(area, "h", 0), 0, 0, 0, night);
        return;
    }
    const char *id = template_view.id;
    if (!strcmp(id, "01-live-home"))
        grid_current_bind(s_dash, 42, 142, 110, 198, 0, 0, 0, night);
    else if (!strcmp(id, "06-energy-orbit"))
        grid_current_bind(s_dash, 1030, 82, 98, 212, 0, 0, 0, night);
    else if (!strcmp(id, "11-electric-car"))
        grid_current_bind(s_dash, 135, 95, 88, 180, 0, 0, 0, night);
    else if (!strcmp(id, "04-daily-balance"))
    {
        grid_current_bind(s_dash, 663, 397, 210, 41, 663, 400, 30, night);
        return;
    }
    else if (!strcmp(id, "08-statistics"))
    {
        grid_current_bind(s_dash, 524, 98, 230, 66, 615, 98, 28, night);
        return;
    }
    else if (!strcmp(id, "10-battery-diagnostics"))
    {
        grid_current_bind(s_dash, 751, 25, 50, 50, 754, 28, 44, night);
        return;
    }
    const cJSON *e, *fallback = NULL;
    cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(scene, "elements"))
    {
        const char *file = ts(e, "file"), *type = ts(e, "type"), *source = ts(e, "source");
        if (!strcmp(type, "image") && (!strcmp(file, "flow_grid.png") ||
            !strcmp(file, "grid.png") || !strcmp(source, "grid")))
        {
            grid_current_bind(s_dash, tn(e, "x", 0), tn(e, "y", 0), tn(e, "w", 0), tn(e, "h", 0),
                              0, 0, 0, night);
            return;
        }
        if (!fallback && !strcmp(type, "value") && !strcmp(source, "grid"))
            fallback = e;
    }
    if (fallback)
        grid_current_bind(s_dash, tn(fallback, "x", 0), tn(fallback, "y", 0),
                          tn(fallback, "w", 0), tn(fallback, "h", 0), 0, 0, 0, night);
    else if (!grid_current_ui.triggers)
        grid_current_bind(s_dash, 751, 25, 50, 50, 754, 28, 44, night);
}

static void template_build(bool night){
    int64_t build_started=esp_timer_get_time();
    clear();template_flow_release_paths();template_node_count=0;template_chart_time=0;
    /*
     * Nappali/éjszakai váltáskor az előző változat dekódolt képei (1280x800
     * ARGB8888 = 4 MiB háttérképenként) még az LVGL kép-gyorsítótárban
     * ülnek, és lefoglalják azt a PSRAM-ot, amit az új háttér dekódolása
     * igényelne. Sikertelen dekódolásnál a háttér egyszerűen elmarad, ezért
     * a már törölt objektumok után, az új felépítés előtt ürítünk. Az SD-ről
     * beolvasott PNG-bájtok megmaradnak, nincs újraolvasás.
     */
    if(template_built_valid&&template_built_night!=night)template_release_cache();
    memset(&solar_journey,0,sizeof(solar_journey));
    template_built_night=night;template_built_valid=true;
    const cJSON *scene=cJSON_GetObjectItem(template_view.document,night?"dark":"light");
    /*
     * A régebbi SD-kártyán lévő három gyári téma még sávos RGB565
     * színátmenetet tartalmazhat. A javítás OTA-val is működjön,
     * ne követelje meg a sablon ZIP-ek ismételt telepítését.
     * Egyéni telepített témákhoz nem nyúlunk.
     */
    uint32_t background=tc(scene,"background",night?BG_DARK:BG_LIGHT);
    bool no_gradient=false;
    if(!strcmp(template_view.id,"04-daily-balance")){
        background=night?0x1B2E38:0xE5F1ED;no_gradient=true;
    }else if(!strcmp(template_view.id,"05-calm-home")){
        background=night?0x223432:0xE8F0E7;no_gradient=true;
    }else if(!strcmp(template_view.id,"06-energy-orbit")){
        background=night?0x1B263C:0xE8EEF7;no_gradient=true;
    }else if(!strcmp(template_view.id,"08-statistics")){
        background=night?0x1B2B38:0xE8F2EE;no_gradient=true;
    }
    screen_style(s_screen,night);bg_color_if_changed(s_screen,c(background),0);
    s_dash=lv_obj_create(s_screen);lv_obj_set_size(s_dash,W,H);screen_style(s_dash,night);
    lv_obj_set_style_radius(s_dash,0,0);
    bg_color_if_changed(s_dash,c(background),0);
    if(!no_gradient&&*ts(scene,"gradient")){
        lv_obj_set_style_bg_grad_color(s_dash,c(tc(scene,"gradient",BG_LIGHT)),0);
        lv_obj_set_style_bg_grad_dir(s_dash,LV_GRAD_DIR_HOR,0);
    }
    const cJSON *palette=cJSON_GetObjectItem(scene,"palette");
    lv_obj_remove_flag(s_dash,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_GESTURE_BUBBLE);
    const cJSON *e;cJSON_ArrayForEach(e,cJSON_GetObjectItem(scene,"elements")){
        template_node_t *node=&template_nodes[template_node_count++];memset(node,0,sizeof(*node));node->spec=e;node->needs=template_node_needs(e);
        const char *type=ts(e,"type");int x=tn(e,"x",0),y=tn(e,"y",0),w=tn(e,"w",1),h=tn(e,"h",1);
        /* A Nap pályán az állapotbuborék is maradjon látható a kukasor alatt.
         * A Statisztika tömör fejlécében az alcím a Zolee név mellé kerül.
         * Egy saját waste_calendar pozícióval rendelkező csomaghoz nem nyúlunk. */
        if (!cJSON_GetObjectItemCaseSensitive(scene, "waste_calendar"))
        {
            if (!strcmp(template_view.id, "09-solar-journey") &&
                !strcmp(type, "value") && !strcmp(ts(e, "source"), "status") && x == 40 && y == 108)
                y = 142;
            if (!strcmp(template_view.id, "08-statistics") &&
                !strcmp(type, "label") && !strcmp(ts(e, "text"), "Energy Flow Monitor"))
            {
                x = 112;
                y = 32;
                w = 165;
            }
        }

        /* A gyári Energiakör régi (SD-n lévő) v7-v8-as sablonjait
         * OTA után is javítjuk; a v9 már tartalmazza az új pozíciókat. */
        if(!strcmp(template_view.id,"06-energy-orbit")&&
           tn(template_view.document,"version",9)<9){
            const char *source=ts(e,"source"),*label=ts(e,"text"),*file=ts(e,"file");
            if(!strcmp(type,"image")&&(!strcmp(file,"flow_house.png")||!strcmp(file,"flow_battery.png")))x=1060;
            else if((!strcmp(type,"label")&&(!strcmp(label,"Otthon")||!strcmp(label,"Akkumulátor")||!strcmp(label,"Töltöttség")))||
                    (!strcmp(type,"value")&&(!strcmp(source,"home")||!strcmp(source,"battery")||!strcmp(source,"soc")))){
                x=1020;w=200;
            }
        }
        uint32_t text=tc(e,"color",night?TEXT_DARK:TEXT_LIGHT);
        /* A felhasználó SD-jén még a korábbi Élő otthon v9 (vagy régebbi)
         * csomag lehet: OTA után is piros legyen a Fogyasztás ma értéke.
         * Az árnyék külön (fekete) eleme változatlan marad. */
        if(!strcmp(template_view.id,"01-live-home")&&
           tn(template_view.document,"version",10)<10&&
           !strcmp(type,"value")&&!strcmp(ts(e,"source"),"consumption_today")&&
           !cJSON_IsTrue(cJSON_GetObjectItem(e,"shadow")))
            text=night?0xE66B6B:0xFF1744;
        if(!strcmp(type,"label")||!strcmp(type,"value")){
            if (cJSON_IsTrue(cJSON_GetObjectItem(e, "status_bubble")))
            {
                /* A háttér az árnyék alá kerül; mindhárom réteg együtt rejthető. */
                node->bubble = lv_obj_create(s_dash);
                lv_obj_remove_style_all(node->bubble);
                lv_obj_set_pos(node->bubble, x - 12, y - 8);
                lv_obj_set_size(node->bubble, w + 24, h + 16);
                lv_obj_set_style_radius(node->bubble, 16, 0);
                lv_obj_set_style_bg_color(node->bubble,
                    c(tc(e, "background", night ? 0x13283B : 0xFFFFFF)), 0);
                lv_obj_set_style_bg_opa(node->bubble, tn(e, "opacity", 245), 0);
                lv_obj_set_style_border_width(node->bubble, 1, 0);
                lv_obj_remove_flag(node->bubble, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
                lv_obj_add_flag(node->bubble, LV_OBJ_FLAG_GESTURE_BUBBLE);
            }
            if(cJSON_IsTrue(cJSON_GetObjectItem(e,"text_shadow"))){
                int offset=tn(e,"shadow_offset",1);
                node->detail=lbl(s_dash,!strcmp(type,"label")?(!hu()&&*ts(e,"text_en")?ts(e,"text_en"):ts(e,"text")):"",
                    x+offset,y+offset,tf(tn(e,"font",20)),tc(e,"shadow_color",0x000000));
                lv_obj_set_size(node->detail,w,h);lv_label_set_long_mode(node->detail,LV_LABEL_LONG_MODE_DOTS);
                text_opa_if_changed(node->detail,tn(e,"shadow_opacity",100),0);
                if(!strcmp(ts(e,"align"),"center"))lv_obj_set_style_text_align(node->detail,LV_TEXT_ALIGN_CENTER,0);
                else if (!strcmp(ts(e, "align"), "right"))
                    lv_obj_set_style_text_align(node->detail, LV_TEXT_ALIGN_RIGHT, 0);
            }
            node->obj=lbl(s_dash,!strcmp(type,"label")?(!hu()&&*ts(e,"text_en")?ts(e,"text_en"):ts(e,"text")):"",x,y,tf(tn(e,"font",20)),text);
            lv_obj_set_size(node->obj,w,h);lv_label_set_long_mode(node->obj,LV_LABEL_LONG_MODE_DOTS);
            if(!strcmp(ts(e,"align"),"center"))lv_obj_set_style_text_align(node->obj,LV_TEXT_ALIGN_CENTER,0);
            else if (!strcmp(ts(e, "align"), "right"))
                lv_obj_set_style_text_align(node->obj, LV_TEXT_ALIGN_RIGHT, 0);
        }else if(!strcmp(type,"image")||!strcmp(type,"weather")){
            node->obj=lv_image_create(s_dash);
            if(!strcmp(type,"image"))template_image(node->obj,ts(e,"file"),w,h);
            lv_obj_set_pos(node->obj,x,y);
        }else if(!strcmp(type,"flow")){
            template_path(node,e);
            const int width=tn(e,"radius",3),glow=tn(e,"glow",0);
            if(glow>0)
                node->detail=template_flow_object(s_dash,node,x,y,w,h,text,width+glow,9);
            node->obj=template_flow_object(s_dash,node,x,y,w,h,text,width,38);
            /* Kiemelt fehér mag, színes perem és fényudvar.
             * A 28 px-es Energiautaknál is jól látszanak a pontok. */
            int diameter=tn(e,"dot_size",width>=16?14:11);
            if(diameter<3)diameter=3;
            if(diameter>18)diameter=18;
            for(int i=0;i<4;i++){
                node->dots[i]=shape(s_dash,x,y,diameter,diameter,0xFFFFFF,LV_RADIUS_CIRCLE);
                lv_obj_set_style_border_width(node->dots[i],diameter<=7?1:2,0);
                border_color_if_changed(node->dots[i],c(text),0);
                lv_obj_set_style_shadow_color(node->dots[i],c(text),0);
                lv_obj_set_style_shadow_width(node->dots[i],diameter<=7?3:(glow>0?glow+5:8),0);
                lv_obj_set_style_shadow_opa(node->dots[i],LV_OPA_70,0);
                /* A felül lévő pontok ne nyeljék el a témalapozó gesztust. */
                lv_obj_remove_flag(node->dots[i],LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
                lv_obj_add_flag(node->dots[i],LV_OBJ_FLAG_GESTURE_BUBBLE|LV_OBJ_FLAG_HIDDEN);
            }
        }else if(!strcmp(type,"solar_timeline")){
            solar_timeline_build(node,night);
        }else if(!strcmp(type,"solar_arc")){
            /* A napút pontosan LVGL-vonalakból áll, kis memóriaigénnyel.
             * A felső és alsó ív külön sablonelem, ezért eltérő színt kaphat. */
            int cx=tn(e,"center_x",w/2),cy=tn(e,"center_y",h/2);
            int rx=tn(e,"radius_x",w/2),ry=tn(e,"radius_y",h/2);
            bool lower=cJSON_IsTrue(cJSON_GetObjectItem(e,"night_arc"));
            node->point_count=65;
            for(unsigned k=0;k<65;k++){
                float angle=(float)3.14159265358979323846*(lower?(1.f+k/64.f):(1.f-k/64.f));
                node->points[k].x=cx+rx*cosf(angle);
                node->points[k].y=cy-ry*sinf(angle);
            }
            node->obj=lv_line_create(s_dash);lv_line_set_points(node->obj,node->points,node->point_count);
            lv_obj_set_pos(node->obj,x,y);
            lv_obj_set_style_line_width(node->obj,tn(e,"radius",3),0);
            lv_obj_set_style_line_color(node->obj,c(text),0);
            lv_obj_set_style_line_opa(node->obj,lower?LV_OPA_60:LV_OPA_COVER,0);
        }else if(!strcmp(type,"solar_disc")){
            /* A napkorong külön, kis LVGL objektum: nincs teljes képes újrarajzolás. */
            /* A grafikai csomag különálló napkorongját használjuk, ha van.
             * Régi SD-sablon esetén megtartjuk a vektoros kört. */
            const lv_image_dsc_t *disc=template_find_image(ts(e,"file"),w,h);
            if(!strcmp(template_view.id,"09-solar-journey")){
                solar_journey.node=node;
                solar_journey.daylight=!night;
                solar_journey.sun=night?solar_scene_image("light"):disc;
                solar_journey.moon=night?disc:solar_scene_image("dark");
                /* Hiányos régi képpárnál mindkét állapotot az eredeti,
                 * színezhető vektorkoronggal mutatjuk. */
                if(!solar_journey.sun || !solar_journey.moon){
                    solar_journey.sun=solar_journey.moon=disc=NULL;
                }
            }
            /* A fényudvar külön alakzat, ezért a PNG alfa-rétege mögött is
             * látható. A kép soha nem kap négyszögű háttérkitöltést. */
            node->detail=shape(s_dash,x-6,y-6,w+12,h+12,text,LV_RADIUS_CIRCLE);
            bg_opa_if_changed(node->detail,LV_OPA_10,0);
            lv_obj_set_style_shadow_color(node->detail,c(text),0);
            lv_obj_set_style_shadow_width(node->detail,tn(e,"glow",20),0);
            if(disc){
                node->obj=lv_image_create(s_dash);
                template_set_image(node->obj,disc,w,h);
                lv_obj_set_pos(node->obj,x,y);
            }else{
                node->obj=shape(s_dash,x,y,w,h,text,LV_RADIUS_CIRCLE);
            }
            lv_obj_set_style_shadow_color(node->obj,c(text),0);
            lv_obj_set_style_shadow_width(node->obj,0,0);
        }else if(!strcmp(type,"pulse")){
            node->obj=shape(s_dash,x,y,w,h,text,LV_RADIUS_CIRCLE);
            lv_obj_set_style_shadow_color(node->obj,c(text),0);
            lv_obj_set_style_shadow_width(node->obj,tn(e,"glow",20),0);
        }else if(!strcmp(type,"bar")){
            node->obj=lv_bar_create(s_dash);lv_obj_set_pos(node->obj,x,y);lv_obj_set_size(node->obj,w,h);lv_bar_set_range(node->obj,0,tn(e,"max",100));
            bg_color_if_changed(node->obj,c(text),LV_PART_INDICATOR);bg_color_if_changed(node->obj,c(tc(e,"background",night?0x24312D:0xE2EAE5)),0);
            if(*ts(e,"outline_color")){
                for(int part=0;part<2;part++){lv_style_selector_t selector=part?LV_PART_INDICATOR:LV_PART_MAIN;
                    lv_obj_set_style_border_width(node->obj,1,selector);border_color_if_changed(node->obj,c(tc(e,"outline_color",0)),selector);}
            }
        }else if(!strcmp(type,"gauge")){
            if(*ts(e,"outline_color")){
                node->detail=lv_arc_create(s_dash);lv_obj_set_pos(node->detail,x-1,y-1);lv_obj_set_size(node->detail,w+2,h+2);lv_arc_set_range(node->detail,0,tn(e,"max",15)*10);
                lv_arc_set_bg_angles(node->detail,135,405);
                for(int part=0;part<2;part++){lv_style_selector_t selector=part?LV_PART_INDICATOR:LV_PART_MAIN;lv_obj_set_style_arc_color(node->detail,c(tc(e,"outline_color",0)),selector);lv_obj_set_style_arc_width(node->detail,part?16:14,selector);}
                opa_if_changed(node->detail,LV_OPA_TRANSP,LV_PART_KNOB);lv_obj_remove_flag(node->detail,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
            }
            node->obj=lv_arc_create(s_dash);lv_obj_set_pos(node->obj,x,y);lv_obj_set_size(node->obj,w,h);lv_arc_set_range(node->obj,0,tn(e,"max",15)*10);
            lv_arc_set_bg_angles(node->obj,135,405);lv_obj_set_style_arc_color(node->obj,c(text),LV_PART_INDICATOR);lv_obj_set_style_arc_width(node->obj,14,LV_PART_INDICATOR);
            lv_obj_set_style_arc_color(node->obj,c(tc(e,"background",night?0x25394A:0xDFE8ED)),0);lv_obj_set_style_arc_width(node->obj,12,0);opa_if_changed(node->obj,LV_OPA_TRANSP,LV_PART_KNOB);
        }else if(!strcmp(type,"chart")){
            bool consumption=!strcmp(ts(e,"kind"),"consumption");
            const char *kind=ts(e,"kind");
            app_chart_kind_t chart_kind=!strcmp(kind,"solar_hourly")?APP_CHART_SOLAR_HOURLY:!strcmp(kind,"grid")?APP_CHART_GRID:!strcmp(kind,"battery")?APP_CHART_BATTERY:
                !strcmp(kind,"soc")?APP_CHART_SOC:!strcmp(kind,"week")?APP_CHART_WEEK:!strcmp(kind,"month")?APP_CHART_MONTH:
                consumption?APP_CHART_CONSUMPTION:APP_CHART_PRODUCTION;
            uint32_t first=tc(palette,consumption?"grid":"pv",tone(consumption?RED:GREEN,night));
            uint32_t second=tc(palette,consumption?"pv":"home",tone(consumption?GREEN:ORANGE,night));
            if(chart_kind==APP_CHART_SOLAR_HOURLY){first=0x23B779;second=0xFFCB35;}
            if(chart_kind==APP_CHART_GRID){first=tc(palette,"grid",RED);second=tc(palette,"home",ORANGE);}
            else if(chart_kind==APP_CHART_BATTERY||chart_kind==APP_CHART_SOC)first=tc(palette,"battery",BLUE);
            if(chart_kind==APP_CHART_BATTERY){first=tc(e,"negative_color",first);second=tc(e,"positive_color",first);}
            node->obj=app_chart_create_kind(s_dash,chart_kind,night,first,second,tc(palette,(chart_kind==APP_CHART_WEEK||chart_kind==APP_CHART_MONTH)?"grid":"battery",tone(BLUE,night)));
            if(cJSON_IsTrue(cJSON_GetObjectItem(e,"reference_style")))app_chart_set_reference_style(node->obj);
            lv_obj_set_pos(node->obj,x+35,y+8);lv_obj_set_size(node->obj,w-45,h-35);
            /* A teljes tengelyfelirat-csoport együtt tűnik el a diagrammal. */
            node->detail = lv_obj_create(s_dash);
            lv_obj_remove_style_all(node->detail);
            lv_obj_remove_flag(node->detail, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_flag(node->detail, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
            lv_obj_set_pos(node->detail, x, y);
            lv_obj_set_size(node->detail, w, h);
            if(cJSON_IsTrue(cJSON_GetObjectItem(e,"reference_style")))lbl(node->detail,chart_kind==APP_CHART_SOC?"%":"kW",w-32,1,APP_FONT_12,text);
            for(int i=0;i<3;i++)node->axis[i]=lbl(node->detail,"",0,(h-35)*i/2,APP_FONT_12,text);
            if(chart_kind==APP_CHART_WEEK||chart_kind==APP_CHART_MONTH){
                lbl(node->detail,chart_kind==APP_CHART_WEEK?tr("Hétfő – Vasárnap · kWh","Mon – Sun · kWh"):tr("1 – hónap vége · kWh","1 – month end · kWh"),35,h-19,APP_FONT_12,text);
            }else for(int i=0;i<5;i++){char time[8];snprintf(time,sizeof(time),"%02d:00",i*6);lbl(node->detail,time,20+(w-46)*i/4,h-19,APP_FONT_12,text);}
        }else{
            node->obj=lv_obj_create(s_dash);lv_obj_remove_style_all(node->obj);lv_obj_set_pos(node->obj,x,y);lv_obj_set_size(node->obj,w,h);
            bg_color_if_changed(node->obj,c(tc(e,"background",night?CARD_DARK:CARD_LIGHT)),0);bg_opa_if_changed(node->obj,tn(e,"opacity",255),0);lv_obj_set_style_radius(node->obj,tn(e,"radius",16),0);
            if(*ts(e,"outline_color")){
                lv_obj_set_style_border_width(node->obj,tn(e,"outline_width",1),0);
                border_color_if_changed(node->obj,c(tc(e,"outline_color",BLUE)),0);
                lv_obj_set_style_border_opa(node->obj,LV_OPA_60,0);
            }
        }
        if(node->obj){lv_obj_remove_flag(node->obj,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);lv_obj_add_flag(node->obj,LV_OBJ_FLAG_GESTURE_BUBBLE);}
    }
#ifndef APP_TEMPLATE_DESKTOP
    /* Az általános elemépítés a dekorációk érintését letiltja. A Napot
     * utána kötjük be, így az alsó és a felső íven is elérhető marad. */
    if (solar_journey.node && solar_journey.node->obj) moon_bind(solar_journey.node->obj);
#endif
    /* A pontok mindig a többi grafikus elem fölé kerülnek.
     * Egy később létrehozott energiaút sem fedheti el őket. */
    for(unsigned j=0;j<template_node_count;j++){
        template_node_t *flow=&template_nodes[j];
        if(strcmp(ts(flow->spec,"type"),"flow"))continue;
        for(int d=0;d<4;d++)if(flow->dots[d])lv_obj_move_foreground(flow->dots[d]);
    }
    /* A kijelölt fedőikon vagy pulzáló csomópont a pontok fölé kerülhet. */
    for(unsigned j=0;j<template_node_count;j++){
        template_node_t *node=&template_nodes[j];
        const char *type=ts(node->spec,"type");
        if((!strcmp(type,"image")||!strcmp(type,"pulse"))&&cJSON_IsTrue(cJSON_GetObjectItem(node->spec,"foreground")))lv_obj_move_foreground(node->obj);
    }
    template_status_front();
    unsigned n=template_view.catalogue_count;
    for(unsigned i=0;i<n;i++)shape(s_dash,640-(int)n*10+(int)i*20,781,7,7,i==template_view.catalogue_index?tone(GREEN,night):(night?0x53626A:0xC8CFD4),LV_RADIUS_CIRCLE);
    s_sd_warn=lbl(s_dash,tr("SD-kártya hiba","SD card error"),20,776,APP_FONT_12,ORANGE);
    lv_obj_add_flag(s_sd_warn,LV_OBJ_FLAG_HIDDEN);
    if (s_cfg.data_recept_mode == APP_DATA_LOXONE) home_bind_hotspot(s_dash, scene);
    template_waste_bind(night);
    template_grid_current_bind(scene, night);
    s_dash_created=true;s_view=VIEW_DASHBOARD;
    /*
     * A sok nagy PNG-vel és négy animált energiaúttal rajzolt gyári
     * témákra ne tegyünk teljes képernyős áttűnést: a 1280x800 képkocka
     * alfa-kompozitálása és újrarajzolása a lapozást érezhetően lassítja.
     */
    bool heavy_transition=!strcmp(template_view.id,"02-energy-paths")||
                          !strcmp(template_view.id,"06-energy-orbit");
    if(template_enter_transition && !heavy_transition){
        lv_anim_t anim;lv_anim_init(&anim);lv_anim_set_var(&anim,s_dash);
        lv_anim_set_exec_cb(&anim,template_opacity);lv_anim_set_values(&anim,0,255);
        lv_anim_set_duration(&anim,160);lv_anim_set_path_cb(&anim,lv_anim_path_ease_out);
        lv_anim_start(&anim);
    }
    template_enter_transition=false;
    if(template_switch.active&&!template_switch.build_done_us){
        template_switch.build_us+=esp_timer_get_time()-build_started;
        template_switch.build_done_us=esp_timer_get_time();
        template_switch.frame_pending=true;
        if(!template_switch.id[0])
            snprintf(template_switch.id,sizeof(template_switch.id),"%s",template_view.id);
    }
}
/* A gyári műszerek alapskálája 15 kW. Nagyobb mérésnél az ív és számozása
 * ugyanazt a következő teljes tartományt használja (30, 60, 120, ... kW). */
static int template_power_scale(int base_kw, double value)
{
    while (base_kw < APP_DIRECT_POWER_MAX_KW && fabs(value) > base_kw) base_kw *= 2;
    return base_kw;
}

static void template_gauge_value(void *object,int32_t value){
    lv_arc_set_value(object,value);
    for(unsigned i=0;i<template_node_count;i++)if(template_nodes[i].obj==object){
        if(template_nodes[i].detail)lv_arc_set_value(template_nodes[i].detail,value);break;
    }
}
/* A Nap pálya akkuágának aktív vonala ugyanazt az ágat követi, mint a pontok.
 * A vektor és a két LVGL-objektum megmarad; csak útváltáskor épül újra a geometria. */
static void template_solar_battery_route(template_node_t *node,const app_energy_sample_t *sample){
    if(strcmp(template_view.id,"09-solar-journey")||strcmp(ts(node->spec,"type"),"flow")||strcmp(ts(node->spec,"source"),"battery")||node->point_count!=3||!node->flow_path)return;
    template_node_t *pv=NULL;
    for(unsigned i=0;i<template_node_count;i++)
        if(!strcmp(ts(template_nodes[i].spec,"type"),"flow")&&!strcmp(ts(template_nodes[i].spec,"source"),"pv_home"))pv=&template_nodes[i];
    if(!pv||pv->point_count<2)return;
    float house_x=tn(pv->spec,"x",0)+pv->points[pv->point_count-1].x-tn(node->spec,"x",0);
    app_energy_split_t split=app_energy_split(sample->power_pv_kw,sample->power_full_kw,sample->power_bat_kw);
    double charge=fmax(0,-node->power),pv_charge=fmin(charge,split.pv_stored);
    unsigned branches=node->power>=.001?2:((pv_charge>=.001?1:0)|((charge-pv_charge)>=.001?2:0));
    if(branches==node->battery_branches)return;
    node->battery_branches=branches;
    lv_vector_path_clear(node->flow_path);
    lv_fpoint_t corner={node->points[1].x,node->points[1].y},bottom={node->points[2].x,node->points[2].y};
    lv_fpoint_t start={(branches==2)?house_x:node->points[0].x,node->points[0].y};
    lv_vector_path_move_to(node->flow_path,&start);
    lv_vector_path_line_to(node->flow_path,&corner);lv_vector_path_line_to(node->flow_path,&bottom);
    if(branches==3){
        start=(lv_fpoint_t){house_x,corner.y};
        lv_vector_path_move_to(node->flow_path,&start);lv_vector_path_line_to(node->flow_path,&corner);
    }
    lv_obj_invalidate(node->obj);if(node->detail)lv_obj_invalidate(node->detail);
}
/* A frissítés és az animáció ugyanazt a fényudvar-állapotot alkalmazza. */
static void template_solar_halo(template_node_t *node,const app_energy_sample_t *s,float dt){
    double pv=fmax(0,s->power_pv_kw);
    if(!s->sun_position_valid)return;
    float fraction=(float)fmin(pv/8.,1.);
    bool daylight=node==solar_journey.node ? solar_journey.daylight : !s->night_mode&&s->sun_altitude_deg>0;
    /* Fix 1,2 ciklus/s: a termelés csak a végső körméretet adja.
     * 8 kW-tól a korábbi maximális méret; nullánál nincs fényudvar. */
    node->phase=fmodf(node->phase+dt*(daylight?1.2f:1.f/4.2f),1.f);
    float wave=.5f+.5f*sinf(node->phase*6.2831853f);
    /* Az éjszakai halvány kék napkorong NEM pulzál. */
    if(node->detail){
        /* A hold képe nem pulzál: csak a mögötte lévő áttetsző
         * fénygyűrű lélegzik lassan, +/- 2 px kiterjedéssel. */
        /* Az apró méretváltozást finom alpha-/glow-átmenet
         * egészíti ki: nem ugrál 1 px-es lépésekben a fény. */
        const int pad=6+(int)lroundf(2.f*wave);
        const int disc_w=tn(node->spec,"w",40),disc_h=tn(node->spec,"h",40);
        const int width=daylight?1+(int)lroundf((disc_w+55)*fraction*node->phase):disc_w+2*pad;
        const int height=daylight?1+(int)lroundf((disc_h+55)*fraction*node->phase):disc_h+2*pad;
        if(lv_obj_get_style_width(node->detail,0)!=width || lv_obj_get_style_height(node->detail,0)!=height)
            lv_obj_set_size(node->detail,width,height);
        lv_obj_set_pos(node->detail,lv_obj_get_style_x(node->obj,0)+(disc_w-width)/2,lv_obj_get_style_y(node->obj,0)+(disc_h-height)/2);
        /* A nap középpontjából induló kitöltött kör kifelé halad,
         * és a teljes méret elérése előtt nullára halványul. */
        lv_opa_t ring_alpha=daylight&&pv>0?(lv_opa_t)lroundf(190.f*(1.f-node->phase)):0;
        /* Csak változáskor írunk: a template_update minden 200 ms-os körben
         * dt=0-val is meghívja, ilyenkor azonos értéknél nincs újrarajzolás.
         * Az animációs tick változó értékei továbbra is azonnal érvényesülnek. */
        border_width_if_changed(node->detail,daylight?2:0,0);
        border_opa_if_changed(node->detail,ring_alpha,0);
        shadow_width_if_changed(node->detail,daylight?8:10+(int)lroundf(4.f*wave),0);
        shadow_opa_if_changed(node->detail,daylight?ring_alpha:(lv_opa_t)(35+20*wave),0);
        bg_opa_if_changed(node->detail,daylight?(pv>0?(lv_opa_t)lroundf(110.f*(1.f-node->phase)):0):(lv_opa_t)(22+16*wave),0);
    }
}
/* Azonos ívhossz szerinti interpoláció mindkét égitesthez. */
static void journey_point(const cJSON *arc, double travel, int *x, int *y)
{
    double length=0.;
    const cJSON *prev=NULL,*pt=NULL;
    cJSON_ArrayForEach(pt,arc){
        if(prev)length+=hypot((double)(tn(pt,"x",0)-tn(prev,"x",0)),
                               (double)(tn(pt,"y",0)-tn(prev,"y",0)));
        prev=pt;
    }
    double target=length*travel;
    int cx=tn(cJSON_GetArrayItem(arc,0),"x",452);
    int cy=tn(cJSON_GetArrayItem(arc,0),"y",383);
    prev=NULL;
    cJSON_ArrayForEach(pt,arc){
        if(prev){
            double dx=tn(pt,"x",0)-tn(prev,"x",0);
            double dy=tn(pt,"y",0)-tn(prev,"y",0);
            double dist=hypot(dx,dy);
            if(target<=dist){
                double ratio=dist>0?fmax(0.,fmin(1.,target/dist)):0.;
                cx=(int)lround(tn(prev,"x",0)+dx*ratio);
                cy=(int)lround(tn(prev,"y",0)+dy*ratio);
                break;
            }
            target-=dist;
            cx=tn(pt,"x",cx);cy=tn(pt,"y",cy);
        }
        prev=pt;
    }
    *x = cx;
    *y = cy;
}

#ifndef APP_TEMPLATE_DESKTOP
#include "app_moon_ui.inc"
#endif
static void template_update(const app_energy_sample_t *s,const app_stats_snapshot_t *stats){
    /* A sablonok is az aktuális csomagot adják át az animációs timernek. */
    s_animation_sample=*s;
    uint8_t missing = (s->grid_unavailable ? NEED_GRID : 0) | (s->home_unavailable ? NEED_HOME : 0) |
        (s->battery_unavailable ? NEED_BAT : 0) | (s->battery_power_unavailable ? NEED_POWER : 0) |
        (s->soc_unavailable ? NEED_SOC : 0) | (!s->battery_temperature_valid ? NEED_TEMP : 0);
    if (s->home_unavailable || (!s->battery_unavailable && s->battery_power_unavailable))
        missing |= NEED_SPLIT;
    /* Csak az autós nézet kér kis RAM-pillanatképet; más témák nem
     * járják be a fogyasztókat és nem foglalnak újabb munkapuffert. */
    template_ev = (app_ev_charging_t){0};
    if (s_cfg.data_recept_mode == APP_DATA_LOXONE &&
        !strcmp(template_view.id, APP_TEMPLATE_EV_ID))
        (void)app_loxone_ev_snapshot(&template_ev);
    if(app_storage_is_ok())lv_obj_add_flag(s_sd_warn,LV_OBJ_FLAG_HIDDEN);else lv_obj_remove_flag(s_sd_warn,LV_OBJ_FLAG_HIDDEN);
    int64_t now=esp_timer_get_time();bool redraw=!template_chart_time||now-template_chart_time>=5000000;
    for(unsigned i=0;i<template_node_count;i++){
        template_node_t *node=&template_nodes[i];const cJSON *e=node->spec;const char *type=ts(e,"type"),*source=ts(e,"source");
        if(!strcmp(type,"solar_timeline")){
            solar_timeline_update(node,s);
            continue;
        }
        bool visible = (!strcmp(type,"solar_disc") || !strcmp(type,"solar_arc")) ? s->sun_position_valid :
            !strcmp(type,"weather") ? weather_available(s) :
            !strcmp(source,"temperature") ? s->temperature_valid :
            !strcmp(source,"wind") ? s->wind_speed_valid :
            !strcmp(source,"humidity") ? s->relative_humidity_valid :
            (!strcmp(source,"sun_azimuth")||!strcmp(source,"sun_altitude")||
             !strcmp(source,"sunrise")||!strcmp(source,"sunset")||!strcmp(source,"sun_direction")) ? s->sun_position_valid :
            (!strcmp(source,"weather_label")) ? weather_available(s) :
            (!strcmp(source,"battery_capacity")||!strcmp(source,"battery_energy")||!strcmp(source,"battery_summary")) ? s_cfg.energy.battery_capacity_kwh>0 : true;
        if (!strcmp(source, "ev_charging_today") || !strcmp(source, "ev_charging_solar"))
            visible = template_ev.configured;
        if (!strcmp(source, "ev_charging"))
            visible = template_ev.configured &&
                      (strcmp(type, "flow") || template_ev.valid);
        /* A figyelmeztető státusz és az árnyéka normál üzemben együtt tűnjön el. */
        if (!strcmp(source, "status") && cJSON_IsTrue(cJSON_GetObjectItem(e, "hide_when_normal")))
            visible = s->status != 1;
#ifndef APP_TEMPLATE_DESKTOP
        if (node == solar_journey.node && !visible) moon_track(e, 0, 0, s->night_mode, false);
#endif
        visible = visible && !(missing & node->needs);
        weather_visibility(node->obj,visible);
        if(node->detail)weather_visibility(node->detail,visible);
        if(node->bubble)weather_visibility(node->bubble,visible);
        if (!visible)
        {
            node->power = 0;
            for (unsigned d = 0; d < 4; d++)
            {
                if (node->dots[d])
                    lv_obj_add_flag(node->dots[d], LV_OBJ_FLAG_HIDDEN);
            }
            continue;
        }
        double value=template_value(source,s,stats);node->power=value;
        if(!strcmp(type,"solar_disc")){
            /* Egyezik a solar_arc elemek paraméteres félkörével.
             * Nappal: K -> D -> Ny; éjjel: Ny -> É -> K. */
            if(!s->sun_position_valid)continue;

            /* Fotóból kalibrált abszolút napív, külön fényes vonal nélkül. */
            int sunrise=s->sunrise_minute,sunset=s->sunset_minute;
            time_t clock_now=time(NULL);struct tm local_now={0};
            bool clock=localtime_r(&clock_now,&local_now)!=NULL;
            int minute=local_now.tm_hour*60+local_now.tm_min;
            bool daylight=s->sun_altitude_deg>0;
            float travel=(float)(s->sun_azimuth_deg/360.);
            bool journey=node==solar_journey.node;
            if(journey){
                if(template_clock_synced && clock && local_now.tm_year>=120 &&
                   sunrise>=0 && sunrise<1440 && sunset>=0 && sunset<1440 && sunrise!=sunset){
                    /* Napkelte már nappal, napnyugta már éjjel. A moduló az
                     * éjfélen átnyúló nappalt és éjszakát is folytonosan viszi. */
                    int day_minutes=(sunset-sunrise+1440)%1440;
                    int since_rise=(minute-sunrise+1440)%1440;
                    daylight=since_rise<day_minutes;
                    travel=daylight ? (float)since_rise/day_minutes :
                                      (float)(since_rise-day_minutes)/(1440-day_minutes);
                }
                if(solar_journey.daylight!=daylight){
                    solar_journey.daylight=daylight;
                    template_set_image(node->obj,daylight?solar_journey.sun:solar_journey.moon,
                                       tn(e,"w",42),tn(e,"h",42));
                }
            }else if(clock&&sunrise>=0&&sunrise<1440&&sunset>sunrise&&sunset<1440){
                if(daylight)travel=(float)(minute-sunrise)/(float)(sunset-sunrise);
                else{
                    int passed=minute>=sunset?minute-sunset:minute+1440-sunset;
                    travel=(float)passed/(float)(sunrise+1440-sunset);
                }
            }
            travel=fmaxf(0.f,fminf(1.f,travel));
            int px,py;
            const cJSON *arc=cJSON_GetObjectItem(e,daylight?"day_path":"night_path");
            if(cJSON_IsArray(arc)&&cJSON_GetArraySize(arc)>=2){
                int cx, cy;
                journey_point(arc, travel, &cx, &cy);
                px=cx-tn(e,"w",40)/2;py=cy-tn(e,"h",40)/2;
            }else{
                /* A régi sablonok ellipszis módja megmarad. */
                int rx=tn(e,"radius_x",377),cx=tn(e,"center_x",452),cy=tn(e,"center_y",356);
                int ry=tn(e,daylight?"radius_y":"night_radius_y",244);
                float angle=travel*3.14159265358979323846f;
                px=cx+(int)lroundf((daylight?-1.f:1.f)*cosf(angle)*rx)-tn(e,"w",40)/2;
                py=cy+(int)lroundf((daylight?-1.f:1.f)*sinf(angle)*ry)-tn(e,"h",40)/2;
            }
            lv_obj_set_pos(node->obj,px,py);
            if(node->detail){
                int pad=(lv_obj_get_width(node->detail)-tn(e,"w",40))/2;
                lv_obj_set_pos(node->detail,px-pad,py-pad);
            }
#ifndef APP_TEMPLATE_DESKTOP
            if (journey) moon_track(e, px+tn(e,"w",42)/2, py+tn(e,"h",42)/2, s->night_mode, true);
#endif
            if(journey ? !solar_journey.sun : !*ts(e,"file")){
                uint32_t disc_color=daylight?0xFFD23B:0x78BFEF;
                bg_color_if_changed(node->obj,c(disc_color),0);
                shadow_color_if_changed(node->obj,c(disc_color),0);
            }
            if(node->detail){
                shadow_color_if_changed(node->detail,c(daylight?0xFFD23B:0x78BFEF),0);
                border_color_if_changed(node->detail,c(daylight?0xFFD23B:0x78BFEF),0);
                bg_color_if_changed(node->detail,c(daylight?0xFFD23B:0x78BFEF),0);
            }
            /* Ne várjunk az első animációs tickre a módváltás után. */
            template_solar_halo(node,s,0.f);
            continue;
        }
        if(!strcmp(type,"flow")){
            template_solar_battery_route(node,s);
            uint32_t flow_color=tc(e,value<0?"negative_color":"positive_color",tc(e,"color",BLUE));
            template_flow_tone(node,flow_color,fabs(value)>=.001);
        }
        const char *scale_source = ts(e, "power_scale");
        if (*scale_source && !strcmp(type, "label")) {
            int scale = template_power_scale(tn(e, "max", 15), template_value(scale_source, s, stats));
            char label[48];
            snprintf(label, sizeof(label), "0                    %d kW", scale);
            label_text_if_changed(node->obj, label);
            if (node->detail) label_text_if_changed(node->detail, label);
        }
        if(!strcmp(type,"value")){char text[128];template_text(text,source,s,stats);
            if(!strcmp(source,"battery_temp")&&!strcmp(template_view.id,"09-solar-journey")){char number[64];fmt_dec(number,sizeof(number),s->battery_temperature_c,0);snprintf(text,sizeof(text),"%s °C",number);}
            label_text_if_changed(node->obj,text);if(node->detail)label_text_if_changed(node->detail,text);
            /* Szigetüzemben és áramszünetre készülve a hátralévő idő kiemelt színű. */
            if(!strcmp(source,"battery_eta")){
                bool alert=s->status==2||s->status==3;
                text_color_if_changed(node->obj,c(alert?(s->night_mode?0xFFB45C:0xC25A00):tc(e,"color",s->night_mode?TEXT_DARK:TEXT_LIGHT)),0);
            }}
        else if(!strcmp(type,"bar")){
            lv_bar_set_value(node->obj,(int)fabs(value),LV_ANIM_OFF);
            if(!strcmp(source,"soc"))bg_color_if_changed(node->obj,c(tone(template_soc_color(e,value),s->night_mode)),LV_PART_INDICATOR);
        }
        else if(!strcmp(type,"gauge")){
            int scale = tn(e,"max",15);
            if (*scale_source) {
                scale = template_power_scale(scale, value);
                if (lv_arc_get_max_value(node->obj) != scale * 10) {
                    lv_arc_set_range(node->obj, 0, scale * 10);
                    if (node->detail) lv_arc_set_range(node->detail, 0, scale * 10);
                }
            }
            int target=(int)fmin(scale*10,fabs(value)*10);
            if(!node->gauge_initialized){template_gauge_value(node->obj,target);node->gauge_initialized=true;node->gauge_target=target;}
            else if(target!=node->gauge_target){
                lv_anim_delete(node->obj,template_gauge_value);node->gauge_target=target;
                if(tn(e,"animate_ms",0)>0){
                    lv_anim_t anim;lv_anim_init(&anim);lv_anim_set_var(&anim,node->obj);lv_anim_set_exec_cb(&anim,template_gauge_value);
                    lv_anim_set_values(&anim,lv_arc_get_value(node->obj),target);lv_anim_set_duration(&anim,tn(e,"animate_ms",280));lv_anim_set_path_cb(&anim,lv_anim_path_ease_out);lv_anim_start(&anim);
                }else template_gauge_value(node->obj,target);
            }
            /* A 200 ms-os frissítés változatlan színnél ne érvénytelenítse a mutatót. */
            arc_color_if_changed(node->obj,c(tc(e,value<0?"negative_color":"positive_color",tc(e,"color",BLUE))),LV_PART_INDICATOR);
        }
        else if(!strcmp(type,"weather")){
            const cJSON *files=cJSON_GetObjectItem(e,"files");
            if(files){
                static const char *keys[]={"sunny","partly_cloudy","cloudy","rain","snow","night"};
                template_image(node->obj,ts(files,keys[weather_kind(s)]),tn(e,"w",128),tn(e,"h",128));
            }else{
                /* Az lv_image_set_src azonos képnél is újrarajzol (LVGL 9.5). */
                const lv_image_dsc_t *weather=weather_asset(weather_kind(s));
                if(lv_image_get_src(node->obj)!=weather)lv_image_set_src(node->obj,weather);
                lv_image_set_pivot(node->obj,0,0);
                lv_image_set_scale_x(node->obj,tn(e,"w",128)*256/128);lv_image_set_scale_y(node->obj,tn(e,"h",128)*256/128);
            }
        }else if(!strcmp(type,"chart")&&redraw){
            const char *kind=ts(e,"kind");double maximum=1,minimum=0;
            time_t t=time(NULL);struct tm tmv;localtime_r(&t,&tmv);int minute=tmv.tm_hour*60+tmv.tm_min;
            bool period=!strcmp(kind,"week")||!strcmp(kind,"month");
            if(!strcmp(kind,"solar_hourly")){
                app_chart_update(node->obj,stats,1,minute);
                for(int hour=0;hour<24;hour++){
                    double sum=0;
                    for(int k=0;k<12;k++)sum+=stats->slots[hour*12+k].energy.pv_home_kwh+
                        stats->slots[hour*12+k].energy.pv_stored_kwh+
                        stats->slots[hour*12+k].energy.pv_export_kwh;
                    maximum=fmax(maximum,sum);
                }
                maximum=ceil(maximum);
                for(int j=0;j<3;j++){char text[24];fmt_dec(text,sizeof(text),maximum*(2-j)/2.,j==1?1:0);label_text_if_changed(node->axis[j],text);}
                continue;
            }
            if(period){
                const app_stats_period_t *p=!strcmp(kind,"month")?&s_month_period:&s_week_period;
                app_chart_update_period(node->obj,p);
                for(unsigned j=0;j<p->count;j++)if(p->days[j].valid){
                    maximum=fmax(maximum,fmax(p->days[j].totals.production_kwh,fmax(p->days[j].totals.consumption_kwh,p->days[j].totals.grid_import_kwh)));
                }
            }else{
                for(int j=0;j<APP_STATS_SLOT_COUNT;j++)if(stats->slots[j].valid&&!stats->slots[j].chart_gap&&j*5<=minute){
                    const app_stats_slot_t *slot=&stats->slots[j];
                    maximum=fmax(maximum,!strcmp(kind,"grid")?fabs(slot->grid_kw):!strcmp(kind,"battery")?fabs(slot->battery_kw):!strcmp(kind,"consumption")?slot->load_kw:slot->pv_kw);
                }
                maximum=!strcmp(kind,"soc")?100:ceil(maximum);
                if(!strcmp(kind,"grid")||!strcmp(kind,"battery"))minimum=-maximum;
                app_chart_update(node->obj,stats,maximum,minute);
            }
            maximum=ceil(maximum);
            for(int j=0;j<3;j++){char text[24];fmt_dec(text,sizeof(text),maximum-(maximum-minimum)*j/2,j==1?1:0);label_text_if_changed(node->axis[j],text);}
        }
        if(!cJSON_IsTrue(cJSON_GetObjectItem(e,"shadow"))&&(*ts(e,"positive_color")||*ts(e,"negative_color"))){
            double direction=!strcmp(source,"grid_direction")?s->power_grid_kw:!strcmp(source,"battery_direction")?s->power_bat_kw:value;
            if (!strcmp(type, "value") && strstr(source, "_yesterday_pct"))
            {
                /* A teljes felirat (nyíl és százalék) a megjelenített irány színét kapja,
                 * részleges (~) és nulla tegnapi értékből származó összevetésnél is. */
                const char *text = lv_label_get_text(node->obj);
                direction = strstr(text, "↓") ? -1 : strstr(text, "↑") ? 1 : 0;
            }
            uint32_t color=tc(e,direction<0?"negative_color":"positive_color",tc(e,"color",BLUE));
            /* Az alapértelmezett előjelszínek mellé opcionális nyugalmi szín. */
            if(fabs(direction)<.001)color=tc(e,"zero_color",color);
            if(!strcmp(type,"value"))text_color_if_changed(node->obj,c(color),0);
            if(!strcmp(type,"flow")){
                template_flow_tone(node,color,fabs(value)>=.001);
                for(int d=0;d<4;d++){
                    border_color_if_changed(node->dots[d],c(color),0);
                    style_color_if_changed(node->dots[d],LV_STYLE_SHADOW_COLOR,c(color),0);
                }
            }
        }
        /* A visszatérő hálózat pozitív jelzés; a külön árnyékréteg saját színe marad. */
        if (!strcmp(type, "value") && !strcmp(source, "status") &&
            !cJSON_IsTrue(cJSON_GetObjectItem(e, "shadow")))
            text_color_if_changed(node->obj, c(s->status == 5 ? tc(e, "positive_color", GREEN) :
                                  tc(e, "color", s->night_mode ? TEXT_DARK : TEXT_LIGHT)), 0);
        if (node->bubble)
        {
            border_color_if_changed(node->bubble, c(s->status == 5 ?
                tc(e, "positive_color", GREEN) : tc(e, "color", RED)), 0);
            /* A buborék a szöveghez igazodik, nem takar ki feleslegesen a képből. */
            lv_point_t size;
            lv_text_get_size(&size, lv_label_get_text(node->obj),
                lv_obj_get_style_text_font(node->obj, 0), 0, 0, 1280, LV_TEXT_FLAG_NONE);
            int width = (size.x < tn(e, "w", 1) ? size.x : tn(e, "w", 1)) + 24;
            if (lv_obj_get_width(node->bubble) != width)
                lv_obj_set_width(node->bubble, width);
        }
        if(!strcmp(type,"value")&&!cJSON_IsTrue(cJSON_GetObjectItem(e,"shadow"))&&(!strcmp(source,"wind")||!strcmp(source,"battery_temp"))){
            int warn=!strcmp(source,"wind")?35:40;
            text_color_if_changed(node->obj,c(value>50?RED:value>warn?ORANGE:tc(e,"color",s->night_mode?TEXT_DARK:TEXT_LIGHT)),0);
        }
        /*
         * A régi 07-energy-ledger SD sablonok csak statikus színt adnak meg,
         * ezért a PowerGrid iránytól függő színezést itt is garantáljuk.
         * PowerGrid > 0: vételezés piros; PowerGrid < 0: export citromsárga.
         */
        if(!strcmp(template_view.id,"07-energy-ledger")&&!strcmp(type,"value")&&
          (!strcmp(source,"grid")||!strcmp(source,"grid_direction"))){
            text_color_if_changed(node->obj,c(s->power_grid_kw<0?0xFFEB38:0xE53935),0);
        }
    }
    if(redraw)template_chart_time=now;
}
/* A Nap pálya T-csomópontján a pontok és az aktív vonalak együtt váltanak ágat.
 * A pontok a töltés forrásától függően a PV vagy a ház ágát követik.
 * Két töltőforrás esetén mindkét ág kap saját folyamatos pontsorozatot. */
static bool template_solar_battery_animate(template_node_t *node,float dt){
    if(strcmp(template_view.id,"09-solar-journey")||strcmp(ts(node->spec,"source"),"battery")||node->point_count!=3)return false;
    template_node_t *pv=NULL;
    for(unsigned i=0;i<template_node_count;i++)
        if(!strcmp(ts(template_nodes[i].spec,"type"),"flow")&&!strcmp(ts(template_nodes[i].spec,"source"),"pv_home"))pv=&template_nodes[i];
    if(!pv||pv->point_count<2)return false;
    const float house_x=tn(pv->spec,"x",0)+pv->points[pv->point_count-1].x-tn(node->spec,"x",0);
    if(fabsf(node->points[2].y-node->points[1].y)<1||fabsf(house_x-node->points[1].x)<1||fabsf(node->points[0].x-node->points[1].x)<1)return false;
    app_energy_split_t split=app_energy_split(s_animation_sample.power_pv_kw,s_animation_sample.power_full_kw,s_animation_sample.power_bat_kw);
    double charge=fmax(0,-node->power);
    double pv_charge=fmin(charge,split.pv_stored),grid_charge=fmax(0,charge-pv_charge);
    bool mixed=pv_charge>=.001&&grid_charge>=.001;
    node->phase=app_flow_advance(node->phase,fabs(node->power),node->power<0,dt);
    node->charge_phase[0]=app_flow_advance(node->charge_phase[0],pv_charge,true,dt);
    node->charge_phase[1]=app_flow_advance(node->charge_phase[1],grid_charge,true,dt);
    int count=tn(node->spec,"dot_count",2);if(count<1)count=1;if(count>4)count=4;
    if(mixed&&count<2)count=2;
    for(int d=0;d<4;d++){
        if(d>=count||fabs(node->power)<.001){lv_obj_add_flag(node->dots[d],LV_OBJ_FLAG_HIDDEN);continue;}
        lv_obj_remove_flag(node->dots[d],LV_OBJ_FLAG_HIDDEN);
        bool from_grid=node->power>0||(grid_charge>=.001&&(!mixed||d%2==1));
        lv_point_precise_t start=from_grid?(lv_point_precise_t){house_x,node->points[1].y}:node->points[0];
        float horizontal=fabsf(start.x-node->points[1].x),vertical=fabsf(node->points[2].y-node->points[1].y);
        float phase=node->power>0?node->phase:node->charge_phase[from_grid?1:0];
        unsigned group_count=mixed?(from_grid?count/2:(count+1)/2):count;
        unsigned group_index=mixed?(unsigned)d/2:(unsigned)d;
        float position=fmodf(phase+(float)group_index/group_count,1.f)*(horizontal+vertical);
        float x,y;
        if(position<horizontal){x=start.x+(node->points[1].x-start.x)*position/horizontal;y=start.y;}
        else{x=node->points[1].x;y=node->points[1].y+(node->points[2].y-node->points[1].y)*(position-horizontal)/vertical;}
        lv_obj_set_pos(node->dots[d],tn(node->spec,"x",0)+(int)x-lv_obj_get_width(node->dots[d])/2,
                       tn(node->spec,"y",0)+(int)y-lv_obj_get_height(node->dots[d])/2);
    }
    return true;
}
static void template_animate(float dt){
    if(!template_view.document||!s_dash_created||s_view!=VIEW_DASHBOARD)return;
    for(unsigned n=0;n<template_node_count;n++){
        template_node_t *node=&template_nodes[n];
        if(!strcmp(ts(node->spec,"type"),"solar_disc")){
            template_solar_halo(node,&s_animation_sample,dt);
            continue;
        }
        if(!strcmp(ts(node->spec,"type"),"pulse")){
            node->phase=fmodf(node->phase+dt*.7f,1.f);
            int alpha=145+(int)(110*(.5f+.5f*sinf(node->phase*6.2831853f)));
            bg_opa_if_changed(node->obj,alpha,0);
            lv_obj_set_style_shadow_opa(node->obj,alpha,0);continue;
        }
        if(strcmp(ts(node->spec,"type"),"flow"))continue;
        if (lv_obj_has_flag(node->obj, LV_OBJ_FLAG_HIDDEN)) continue;
        if(template_solar_battery_animate(node,dt))continue;
        bool forward=node->power>=0;
        if(cJSON_IsTrue(cJSON_GetObjectItem(node->spec,"reverse")))forward=!forward;
        node->phase=app_flow_advance(node->phase,fabs(node->power),forward,dt);
        int dot_count=tn(node->spec,"dot_count",4);
        if(dot_count<1)dot_count=1;
        if(dot_count>4)dot_count=4;
        for(int d=0;d<4;d++){
            if(d>=dot_count||fabs(node->power)<.001||node->length<1){lv_obj_add_flag(node->dots[d],LV_OBJ_FLAG_HIDDEN);continue;}lv_obj_remove_flag(node->dots[d],LV_OBJ_FLAG_HIDDEN);
            float position=fmodf(node->phase+(float)d/dot_count,1.f)*node->length;unsigned k=0;
            while(k+2<node->point_count&&position>node->segments[k]){position-=node->segments[k];k++;}
            float ratio=node->segments[k]>0?position/node->segments[k]:0;
            lv_obj_set_pos(node->dots[d],tn(node->spec,"x",0)+(int)(node->points[k].x+(node->points[k+1].x-node->points[k].x)*ratio)-lv_obj_get_width(node->dots[d])/2,
                tn(node->spec,"y",0)+(int)(node->points[k].y+(node->points[k+1].y-node->points[k].y)*ratio)-lv_obj_get_height(node->dots[d])/2);
        }
    }
}

/* A naplópuffer rövid mutexét az LVGL-lock előtt kérjük el.
 * A pillanatképet csak a megnyitott diagnosztikai nézet használja. Zárt nézetnél
 * nem kérdezzük le 200 ms-onként a heap-statisztikát (a legnagyobb szabad blokk
 * a teljes DMA-heapet bejárja) és a Wi-Fi RSSI-t (esp_hosted RPC a C6 felé). */
static bool s_diagnostics_captured;
static void diagnostics_snapshot(void){
    app_diagnostics_capture(&s_diagnostics);
    s_diagnostic_event_count=app_events_snapshot(s_diagnostic_events,15);
    s_diagnostics_captured=true;
}
static void diagnostics_capture(void){
    if(!s_diagnostics_requested){s_diagnostics_captured=false;return;}
    diagnostics_snapshot();
}
/* Közös oldal: tömör adatok balra, a legfrissebb RAM-események jobbra. */
static void diagnostics_close(lv_event_t *event)
{
    (void)event;
    s_diagnostics_requested = false;
    s_diagnostics_captured = false;
    template_loading_requested = !s_cfg.energy_flow_disabled;
    if (event) lv_event_stop_bubbling(event);
}

static void diagnostics_render(app_runtime_state_t rt)
{
    /* Ritka eset: a felfelé húzás a kör pillanatképe után érkezett. Ilyenkor
     * egyszer itt kérjük le, hogy a nézet ne elavult vagy üres adattal épüljön.
     * A következő körtől a lekérdezés ismét az LVGL-lock előtt fut. */
    if (!s_diagnostics_captured)
        diagnostics_snapshot();
    if (s_view != VIEW_DIAGNOSTICS)
    {
        clear();
        screen_style(s_screen, true);
        lbl(s_screen,
            tr("Eszközdiagnosztika", "Device diagnostics"),
            32,
            28,
            APP_FONT_28,
            TEXT_DARK);
        lv_obj_t *hint = lbl(s_screen,
                             tr("Bezárás a jobb felső X gombbal",
                                "Close with the X button in the upper right"),
                             32,
                             73,
                             APP_FONT_16,
                             MUTED_DARK);
        lv_obj_set_width(hint, 560);
        lv_label_set_long_mode(hint, LV_LABEL_LONG_MODE_DOTS);
        const char *titles[] = {
            "Wi-Fi / IP",
            tr("Adatfogadás", "Data input"),
            tr("Utolsó adatcsomag", "Last data packet"),
            tr("SD-kártya", "SD card"),
            tr("Firmware / üzemidő", "Firmware / uptime"),
            "CPU",
            tr("Belső RAM", "Internal RAM"),
            "PSRAM",
            tr("Bluetooth szerep", "Bluetooth role"),
            tr("Saját BT cím", "Local BT address"),
            rt.data_recept_mode == APP_DATA_SLAVE ? tr("Master BT cím", "Master BT address")
                                                  : tr("BT név / párosítási PIN", "BT name / pairing PIN"),
            rt.data_recept_mode == APP_DATA_SLAVE ? tr("Master jelerősség", "Master signal")
                                                  : tr("Kapcsolódó slave-ek", "Connected slaves"),
            tr("Bluetooth állapot", "Bluetooth state"),
            tr("Időszinkron", "Time synchronization")};
        if (rt.ble_enabled && rt.ble_master) {
            lv_obj_t *button = pairing_button(s_screen, "", 352, 28, 272, 36);
            s_pair_window_label = lv_obj_get_child(button, 0);
            lv_obj_set_style_text_font(s_pair_window_label, APP_FONT_14, 0);
            lv_obj_set_style_pad_all(button, 0, 0);
            lv_obj_set_width(s_pair_window_label, 232);
            lv_obj_set_style_text_align(s_pair_window_label, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_align(s_pair_window_label, LV_ALIGN_CENTER, 0, 0);
            lv_obj_t *icon = lv_label_create(button);
            lv_label_set_text(icon, LV_SYMBOL_BLUETOOTH);
            lv_obj_set_style_text_font(icon, LV_FONT_DEFAULT, 0);
            lv_obj_set_style_text_color(icon, c(0xFFFFFF), 0);
            lv_obj_align(icon, LV_ALIGN_LEFT_MID, 7, 0);
            lv_obj_add_event_cb(button, pairing_window_clicked, LV_EVENT_CLICKED, NULL);
        }
        for (int i = 0; i < 14; i++)
        {
            lv_obj_t *card = lv_obj_create(s_screen);
            lv_obj_set_pos(card, 32 + (i % 2) * 296, 118 + (i / 2) * 94);
            lv_obj_set_size(card, 280, 88);
            card_style(card, true);
            lv_obj_set_style_pad_all(card, 0, 0);
            lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);
            lbl(card, titles[i], 16, 8, APP_FONT_14, MUTED_DARK);
            s_diagnostic_values[i] = lbl(card, "", 16, 29, APP_FONT_14, TEXT_DARK);
            lv_obj_set_size(s_diagnostic_values[i], 248, 46);
            lv_label_set_long_mode(s_diagnostic_values[i], LV_LABEL_LONG_MODE_DOTS);
            if (i == 6)
                lv_obj_set_style_text_font(s_diagnostic_values[i], APP_FONT_12, 0);
            if (i == 3 || i == 6 || i == 7)
            {
                int bar = i == 3 ? 0 : i - 5;
                s_diagnostic_bars[bar] = lv_bar_create(card);
                lv_obj_set_pos(s_diagnostic_bars[bar], 16, 78);
                lv_obj_set_size(s_diagnostic_bars[bar], 248, 4);
                lv_bar_set_range(s_diagnostic_bars[bar], 0, 100);
                lv_obj_set_style_bg_color(s_diagnostic_bars[bar], c(0x32465B), LV_PART_MAIN);
                lv_obj_set_style_bg_color(s_diagnostic_bars[bar], c(0x58B89C), LV_PART_INDICATOR);
                lv_obj_add_flag(s_diagnostic_bars[bar], LV_OBJ_FLAG_GESTURE_BUBBLE);
            }
            lv_obj_add_flag(s_diagnostic_values[i], LV_OBJ_FLAG_GESTURE_BUBBLE);
        }
        lv_obj_t *log = lv_obj_create(s_screen);
        lv_obj_set_pos(log, 640, 24);
        lv_obj_set_size(log, 608, 752);
        card_style(log, true);
        lv_obj_set_style_pad_all(log, 0, 0);
        lv_obj_remove_flag(log, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(log, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lbl(log,
            tr("Rendszernapló · legutóbbi események", "System log · latest events"),
            18,
            16,
            APP_FONT_20,
            TEXT_DARK);
        for (int i = 0; i < 15; i++)
        {
            s_diagnostic_log[i] = lbl(log, "", 18, 60 + i * 44, APP_FONT_16, TEXT_DARK);
            lv_obj_set_size(s_diagnostic_log[i], 564, 40);
            lv_label_set_long_mode(s_diagnostic_log[i], LV_LABEL_LONG_MODE_DOTS);
            lv_obj_add_flag(s_diagnostic_log[i], LV_OBJ_FLAG_GESTURE_BUBBLE);
        }
        lv_obj_t *close = pairing_button(s_screen, "X", 1192, 32, 48, 48);
        lv_obj_set_style_radius(close, 24, 0);
        lv_obj_add_event_cb(close, diagnostics_close, LV_EVENT_CLICKED, NULL);
        s_view = VIEW_DIAGNOSTICS;
    }
    char text[192];
    snprintf(text,
             sizeof(text),
             "%s · %d dBm\n%s",
             rt.wifi_connected ? tr("Kapcsolódva", "Connected")
                               : tr("Nincs kapcsolat", "Disconnected"),
             s_diagnostics.rssi,
             s_diagnostics.ip);
    label_text_if_changed(s_diagnostic_values[0], text);
    snprintf(text,
             sizeof(text),
             "%s · %s",
             app_data_mode_label(rt.data_recept_mode),
             app_state_data_ready(&rt) ? tr("Elérhető", "Ready")
                                       : tr("Nem elérhető", "Unavailable"));
    label_text_if_changed(s_diagnostic_values[1], text);
    if (s_diagnostics.packet_age_seconds < 0)
        snprintf(text, sizeof(text), "%s", tr("Még nem érkezett", "No packet received"));
    else
        snprintf(
            text,
            sizeof(text),
            "%lld s · %s",
            (long long)s_diagnostics.packet_age_seconds,
            app_state_data_timed_out(&rt, esp_timer_get_time(), app_config_data_timeout(&s_cfg))
                ? tr("Lejárt adat", "Stale data")
                : tr("Érvényes adat", "Valid data"));
    label_text_if_changed(s_diagnostic_values[2], text);
    /* Két tizedes: nagy kártyán a sablonok néhány tized százalékos változása is látszódjon. */
    double sd_used = s_diagnostics.sd_space_valid
                       ? (double)(s_diagnostics.sd_total_bytes - s_diagnostics.sd_free_bytes) * 100. /
                             (double)s_diagnostics.sd_total_bytes
                       : 0.;
    if (rt.sd_ok && s_diagnostics.sd_space_valid)
        snprintf(text,
                 sizeof(text),
                 "%.2f%% · %.1f / %.1f GiB",
                 sd_used,
                 (double)(s_diagnostics.sd_total_bytes - s_diagnostics.sd_free_bytes) / 1073741824.,
                 (double)s_diagnostics.sd_total_bytes / 1073741824.);
    else
        snprintf(text,
                 sizeof(text),
                 "%s",
                 rt.sd_ok ? tr("Kapacitás lekérése...", "Reading capacity...")
                          : tr("Hiba · kijelzés RAM-ból", "Fault · display from RAM"));
    if (rt.cardless_slave)
        snprintf(text, sizeof(text), "%s\n%s", tr("SD nélkül · belső tár", "No SD · internal storage"),
                 rt.remote_stats_valid ? tr("Master stat.: friss", "Master stats: current") : tr("Master stat.: várakozás", "Master stats: waiting"));
    label_text_if_changed(s_diagnostic_values[3], text);
    lv_bar_set_value(s_diagnostic_bars[0], (int32_t)(sd_used + 0.5), LV_ANIM_OFF);
    if (rt.sd_ok && s_diagnostics.sd_space_valid)
        lv_obj_remove_flag(s_diagnostic_bars[0], LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(s_diagnostic_bars[0], LV_OBJ_FLAG_HIDDEN);
    snprintf(text,
             sizeof(text),
             "%s\n%lld min",
             s_diagnostics.firmware,
             (long long)(s_diagnostics.uptime_seconds / 60));
    label_text_if_changed(s_diagnostic_values[4], text);
    if (s_diagnostics.cpu_valid)
        snprintf(text,
                 sizeof(text),
                 "CPU0 %u%% · CPU1 %u%%",
                 s_diagnostics.cpu_percent[0],
                 s_diagnostics.cpu_percent[1]);
    else
        snprintf(text, sizeof(text), "%s", tr("Mérés indul...", "Starting measurement..."));
    label_text_if_changed(s_diagnostic_values[5], text);
    for (int i = 0; i < 2; i++)
    {
        unsigned total = i ? s_diagnostics.total_psram_kib : s_diagnostics.total_internal_kib;
        unsigned available = i ? s_diagnostics.free_psram_kib : s_diagnostics.free_internal_kib;
        unsigned used = total && available <= total ? (total - available) * 100 / total : 0;
        snprintf(text,
                 sizeof(text),
                 "%u%% · %s %u / %u KiB",
                 used,
                 tr("szabad", "free"),
                 available,
                 total);
        if (!i)
        {
            size_t end = strlen(text);
            snprintf(text + end,
                     sizeof(text) - end,
                     "\nDMA max %u KiB",
                     s_diagnostics.largest_dma_block_bytes / 1024);
        }
        label_text_if_changed(s_diagnostic_values[6 + i], text);
        lv_bar_set_value(s_diagnostic_bars[1 + i], used, LV_ANIM_OFF);
    }
    label_text_if_changed(s_diagnostic_values[8],
                          !rt.ble_enabled ? tr("Kikapcsolva", "Disabled")
                          : rt.ble_master ? "Master (BLE)"
                                          : "Slave (BLE)");
    label_text_if_changed(s_diagnostic_values[9],
                          rt.ble_enabled && rt.ble_address[0] ? rt.ble_address : "-");
    if (rt.ble_enabled && rt.ble_master) {
        snprintf(text, sizeof(text), "ZoleeEnergy\nPIN: %s", s_cfg.data_seed_pin);
        label_text_if_changed(s_diagnostic_values[10], text);
        app_ble_pairing_status_t pairing; app_ble_pairing_status(&pairing);
        snprintf(text, sizeof(text), pairing.seconds ? tr("Párosítás nyitva: %u mp", "Pairing open: %u s")
                                                    : tr("Új párosítás (2 perc)", "New pairing (2 min)"), pairing.seconds);
        if (s_pair_window_label)
        {
            label_text_if_changed(s_pair_window_label, text);
            bg_color_if_changed(lv_obj_get_parent(s_pair_window_label),
                                c(pairing.seconds ? 0x0082FC : 0x284C68), 0);
        }
    } else {
        label_text_if_changed(s_diagnostic_values[10], rt.ble_enabled ?
            (rt.ble_peer[0] ? rt.ble_peer : tr("Keresés...", "Searching...")) : "-");
    }
    if (!rt.ble_enabled)
        snprintf(text, sizeof(text), "-");
    else if (rt.ble_master)
        snprintf(text, sizeof(text), "%u", rt.ble_slaves);
    else if (rt.ble_peer[0])
        snprintf(text, sizeof(text), "%d dBm", rt.ble_rssi);
    else
        snprintf(text, sizeof(text), "-");
    label_text_if_changed(s_diagnostic_values[11], text);
    label_text_if_changed(s_diagnostic_values[12],
                          !rt.ble_enabled      ? tr("Kikapcsolva", "Disabled")
                          : !rt.ble_ready      ? tr("Inicializálás...", "Initializing...")
                          : rt.ble_advertising ? tr("Hirdetés aktív", "Advertising")
                          : rt.ble_scanning    ? tr("Master keresése", "Searching for master")
                          : rt.slave_connected ? tr("Master csatlakoztatva", "Master connected")
                          : rt.ble_master      ? tr("Aktív", "Active")
                                               : tr("Kapcsolódás...", "Connecting..."));
    snprintf(text,
             sizeof(text),
             "%s\n%s",
             rt.data_recept_mode == APP_DATA_SLAVE ? "Bluetooth / master" : "NTP",
             rt.time_synced ? tr("Szinkronizálva", "Synchronized")
                            : tr("Várakozás...", "Waiting..."));
    label_text_if_changed(s_diagnostic_values[13], text);
    for (unsigned i = 0; i < 15; i++)
    {
        if (i >= s_diagnostic_event_count)
        {
            label_text_if_changed(s_diagnostic_log[i],
                                  i == 0 ? tr("Még nincs esemény.", "No events yet.") : "");
            continue;
        }
        const app_event_entry_t *entry = &s_diagnostic_events[s_diagnostic_event_count - 1 - i];
        char stamp[16] = "--:--:--";
        time_t epoch = (time_t)entry->epoch_s;
        struct tm tmv;
        if (epoch >= 1577836800 && localtime_r(&epoch, &tmv))
            strftime(stamp, sizeof(stamp), "%H:%M:%S", &tmv);
        snprintf(text, sizeof(text), "%s  %s", stamp, hu() ? entry->text : entry->text_en);
        label_text_if_changed(s_diagnostic_log[i], text);
        text_color_if_changed(s_diagnostic_log[i],
                              c(entry->level == APP_EVENT_ERROR     ? RED
                                : entry->level == APP_EVENT_WARNING ? ORANGE
                                                                    : TEXT_DARK),
                              0);
    }
}
