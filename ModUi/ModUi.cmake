set(MODUI_DIR "${CMAKE_CURRENT_LIST_DIR}")

function(target_use_modui p_Target)
    target_sources(${p_Target} PRIVATE "${MODUI_DIR}/ModUi.cpp" "${MODUI_DIR}/ModUi.h" "${MODUI_DIR}/KeyRule.h")
    target_include_directories(${p_Target} PRIVATE "${MODUI_DIR}")
endfunction()
