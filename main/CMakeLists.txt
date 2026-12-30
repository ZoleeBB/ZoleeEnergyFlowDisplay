# A teljes PNG készlet és a valódi fájlméretek egy forrásból származnak.
set(app_png_files
    "assets/png/boot_logo.png"
    "assets/png/flow_battery.png"
    "assets/png/flow_grid.png"
    "assets/png/flow_house.png"
    "assets/png/flow_hub.png"
    "assets/png/flow_solar.png"
    "assets/png/grid_off.png"
    "assets/png/mail_box.png"
    "assets/png/header_home_leaf.png"
    "assets/png/metric_coins.png"
    "assets/png/metric_grid_import.png"
    "assets/png/metric_grid_export.png"
    "assets/png/metric_house.png"
    "assets/png/metric_leaf.png"
    "assets/png/mqtt_off.png"
    "assets/png/status_error.png"
    "assets/png/status_grid_restored.png"
    "assets/png/status_island.png"
    "assets/png/status_normal.png"
    "assets/png/status_prepare.png"
    "assets/png/summary_bulb.png"
    "assets/png/summary_co2.png"
    "assets/png/summary_tree.png"
    "assets/png/timeout.png"
    "assets/png/waiting_data.png"
    "assets/png/weather_cloud.png"
    "assets/png/weather_moon.png"
    "assets/png/weather_partly.png"
    "assets/png/weather_rain.png"
    "assets/png/weather_snow.png"
    "assets/png/weather_sun.png"
    "assets/png/weather_humidity.png"
    "assets/png/wifi_off.png"
    "assets/png/wind.png"
)


# Az alkalmazás saját ESP-IDF komponense.
idf_component_register(
    SRCS
        "app_main.c"
        "app_factory_reset.c"
        "app_factory_reset_storage.c"
        "app_setup_wifi.c"
        "app_setup_ui.c"
        "app_inverter.c"
        "app_inverter_discovery.c"
        "app_inverter_discovery_http.c"
        "app_inverter_discovery_modbus.c"
        "app_inverter_settings.c"
        "app_inverter_net.c"
        "app_inverter_identity.c"
        "app_inverter_neighbor.c"
        "app_inverter_mdns.c"
        "app_inverter_weather.c"
        "app_moon.c"
        "app_waste_calendar.c"
        "app_waste_provider.c"
        "app_waste_manual.c"
        "app_waste_vertikal.c"
        "app_waste_cache.c"
        "app_waste_assets.c"
        "app_waste_ui.c"
        "app_waste_display.c"
        "app_waste_runtime.c"
        "app_sky.c"
        "app_inverter_solar.cpp"
        "third_party/SolarCalculator/SolarCalculator.cpp"
        "app_inverter_http.c"
        "app_inverter_http_local.c"
        "app_inverter_http_cloud.c"
        "app_inverter_modbus.c"
        "app_inverter_registers.c"
        "app_inverter_modbus_wire.c"
        "app_inverter_victron.c"
        "app_inverter_victron_model.c"
        "app_ble_seed.c"
        "app_ble_protocol.c"
        "app_ble_profile.c"
        "app_ble_profile_model.c"
        "app_diagnostics.c"
        "app_display.c"
        "app_slave_display.c"
        "app_slave_presence.c"
        "app_slave_presence_service.c"
        "app_slave_display_input.c"
        "app_assets.c"
        "app_chart.c"
        "app_templates.c"
        "app_template_zip.c"
        "app_template_remote.c"
        "app_template_update.c"
        "app_template_raw.c"
        "app_ringtone_zip.c"
        "fonts/app_font_numbers_48.c"
        "fonts/app_font_numbers_96.c"
        "fonts/app_font_12.c"
        "fonts/app_font_14.c"
        "fonts/app_font_16.c"
        "fonts/app_font_wind_bold_16.c"
        "fonts/app_font_18.c"
        "fonts/app_font_brand_16.c"
        "fonts/app_font_brand_20.c"
        "fonts/app_font_20.c"
        "fonts/app_font_22.c"
        "fonts/app_font_28.c"
        "app_config.c"
        "app_backup.c"
        "app_backup_flash.c"
        "app_boot_config.c"
        "app_ble_stats_protocol.c"
        "app_events.c"
        "app_event_store.c"
        "app_ingest.c"
        "app_http.c"
        "app_mqtt.c"
        "app_loxone.c"
        "app_loxone_audio_auth.c"
        "app_loxone_audio_runtime.c"
        "app_loxone_audio_image.c"
        "app_loxone_audio_media.c"
        "app_intercom.c"
        "app_intercom_control.c"
        "app_intercom_arbiter.c"
        "app_ringtones.c"
        "app_ringtone_wav.c"
        "app_intercom_stream.c"
        "app_intercom_audio.c"
        "app_intercom_i2s.c"
        "app_intercom_audio_protocol.c"
        "app_loxone_model.c"
        "app_loxone_home_model.c"
        "app_loxone_home_store.c"
        "app_loxone_home_runtime.c"
        "app_energy_assistant.c"
        "app_loxone_store.c"
        "app_ota.c"
        "app_ota_auto.c"
        "app_ota_release.c"
        "app_payload.c"
        "app_state.c"
        "app_stats.c"
        "app_battery_diagnostics.c"
        "app_storage.c"
        "app_time.c"
        "app_ui.c"
        "app_web.c"
        "app_wifi.c"
    INCLUDE_DIRS "." "${CMAKE_CURRENT_BINARY_DIR}"
    EMBED_FILES ${app_png_files} "assets/raw/waste_popup.rgb565a8"
    REQUIRES
        app_update
        bt
        esp_event
        esp_driver_jpeg
        esp_http_client
        http_parser
        esp_websocket_client
        esp_http_server
        esp_netif
        esp_partition
        esp_timer
        esp_wifi
        fatfs
        sdmmc
        json
        mbedtls
        mqtt
        nvs_flash
)

# Az ESP-IDF korai függőségvizsgálata az idf_component_register() hívásnál
# visszatér. Fájlműveleteket csak a rendes konfigurálási fázisban végzünk.
# A nagy popupgrafika natív mérete; hibás asset esetén a fordítás álljon le.
set(waste_popup_raw "${CMAKE_CURRENT_LIST_DIR}/assets/raw/waste_popup.rgb565a8")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${waste_popup_raw}")
file(SIZE "${waste_popup_raw}" waste_popup_size)
if(NOT waste_popup_size EQUAL 217800)
    message(FATAL_ERROR "Invalid native waste popup artwork size")
endif()
set(asset_sizes_header "${CMAKE_CURRENT_BINARY_DIR}/app_asset_sizes.h")
file(WRITE "${asset_sizes_header}" "/* Generated from PNG file sizes. */\n#pragma once\n")
foreach(png IN LISTS app_png_files)
    set(png_path "${CMAKE_CURRENT_LIST_DIR}/${png}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${png_path}")
    file(SIZE "${png_path}" png_size)
    get_filename_component(png_name "${png}" NAME_WE)
    string(TOUPPER "${png_name}" png_name)
    file(APPEND "${asset_sizes_header}" "#define APP_PNG_${png_name}_SIZE ${png_size}U\n")
endforeach()

# A figyelmeztetéseket megtartjuk, de a régi, egysoros kódrészek formázási
# figyelmeztetései egyelőre ne állítsák meg a buildet.
target_compile_options(
    ${COMPONENT_LIB}
    PRIVATE
    -Wno-error=misleading-indentation
    -Werror=frame-larger-than=8192
)

# A közös 8 KiB-os OTA-vermen ne jelenjen meg nagy helyi tömb.
set_property(SOURCE app_template_update.c APPEND PROPERTY COMPILE_OPTIONS
    -fstack-usage -Werror=frame-larger-than=1024)

# A világítás új kódját a valódi, optimalizált RISC-V fordítóval is mérjük.
# A .su csak build-oldalfájl, nem kerül a firmware-be. Nem növeljük a taskok
# vermét, és a meglévő általános fordítói korlát is változatlan marad.
set_property(SOURCE app_loxone_model.c app_loxone_home_runtime.c app_loxone.c app_ui.c
    APPEND PROPERTY COMPILE_OPTIONS -fstack-usage)
add_custom_command(TARGET ${COMPONENT_LIB} POST_BUILD
    COMMAND "${PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/../tools/check_lighting_stack.py"
            --build-dir "${CMAKE_CURRENT_BINARY_DIR}"
    COMMENT "A vilagitas tenyleges RISC-V veremkereteinek ellenorzese"
    VERBATIM
)

# Az Audio a már létező main és OTA feladat vermét használja. A boot külön
# noinline kerete és a két kis hívókeret a tényleges RISC-V buildből mérhető.
set_property(SOURCE app_main.c app_loxone_audio_runtime.c app_loxone_audio_auth.c
    app_loxone_audio_media.c app_loxone_audio_image.c app_ota_auto.c
    APPEND PROPERTY COMPILE_OPTIONS -fstack-usage)
add_custom_command(TARGET ${COMPONENT_LIB} POST_BUILD
    COMMAND "${PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/../tools/check_audio_stack.py"
            --build-dir "${CMAKE_CURRENT_BINARY_DIR}"
    COMMENT "Az Audio/main/OTA tenyleges RISC-V veremkereteinek ellenorzese"
    VERBATIM
)


# Az lwIP a main archívumon kívül hivatkozik az egyetlen egyedi DNS-hookra.
# A linker a komponensek sorrendjétől függetlenül vegye fel az alkalmazásét.
target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,-u,lwip_hook_netconn_external_resolve")

# BSP 2.0.3 hardcodes use_psram=false. Wrap its display registration, keeping
# managed components intact and the existing rotation/triple-partial mode.
target_link_options(${COMPONENT_LIB} INTERFACE
    "-Wl,--wrap=esp_lv_adapter_register_display"
    "-Wl,-u,__wrap_esp_lv_adapter_register_display"
)

# A BSP duplex hang DMA-pufferei kisebb, korlátos belső munkaterületet kapnak.
target_link_options(${COMPONENT_LIB} INTERFACE
    "-Wl,--wrap=i2s_new_channel"
    "-Wl,-u,__wrap_i2s_new_channel"
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE APP_INTERCOM_DISTRIBUTED=1)


# Egyetlen párosított helyi partner ARP-bejelentéseit figyeljük a TCP/IP szálon.
target_link_options(${COMPONENT_LIB} INTERFACE
    "-Wl,--wrap=etharp_input"
    "-Wl,-u,__wrap_etharp_input"
)
