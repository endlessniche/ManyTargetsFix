set(HM3_SHARED_DIR "${CMAKE_CURRENT_LIST_DIR}")

function(target_use_shared p_Target)
    foreach (s_Kit IN LISTS ARGN)
        if (NOT EXISTS "${HM3_SHARED_DIR}/${s_Kit}")
            message(FATAL_ERROR "shared/${s_Kit} doesn't exist")
        endif ()

        target_include_directories(${p_Target} PRIVATE "${HM3_SHARED_DIR}/${s_Kit}")
    endforeach ()
endfunction()
