# A desktop build az ESP-IDF-be ágyazottal azonos nyers adatot használja.
# A hordozható C-t a buildben készítjük; a repóban csak a natív kép marad.
set(ZOLEE_WASTE_POPUP_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
function(zolee_add_waste_popup_asset target)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(raw "${ZOLEE_WASTE_POPUP_ROOT}/main/assets/raw/waste_popup.rgb565a8")
    set(generator "${ZOLEE_WASTE_POPUP_ROOT}/tools/prepare_waste_popup.py")
    set(generated "${CMAKE_CURRENT_BINARY_DIR}/app_waste_popup_data.c")
    add_custom_command(OUTPUT "${generated}"
        COMMAND "${Python3_EXECUTABLE}" "${generator}" "${raw}" "${generated}" --embed-c
        DEPENDS "${raw}" "${generator}" VERBATIM)
    target_sources(${target} PRIVATE "${generated}")
endfunction()
