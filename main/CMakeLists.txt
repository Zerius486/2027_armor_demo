set(ARMOR_COLOR "" CACHE STRING "Armor static digit color override: blue or red (empty = Kconfig default)")
set(ARMOR_NUMBER "" CACHE STRING "Armor static digit number override: 1..7 (empty = Kconfig default)")
set(ARMOR_EASTER_EGG OFF CACHE BOOL "Internal build option")

if(NOT ARMOR_EASTER_EGG)
    if(NOT "${ARMOR_COLOR}" STREQUAL "")
        string(TOLOWER "${ARMOR_COLOR}" EFFECTIVE_COLOR)
        if(NOT EFFECTIVE_COLOR MATCHES "^(blue|red)$")
            message(FATAL_ERROR "Invalid ARMOR_COLOR='${ARMOR_COLOR}'. Allowed values: blue, red.")
        endif()
    elseif(CONFIG_ARMOR_COLOR_RED)
        set(EFFECTIVE_COLOR "red")
    else()
        set(EFFECTIVE_COLOR "blue")
    endif()

    if(NOT "${ARMOR_NUMBER}" STREQUAL "")
        if(NOT "${ARMOR_NUMBER}" MATCHES "^[1-7]$")
            message(FATAL_ERROR "Invalid ARMOR_NUMBER='${ARMOR_NUMBER}'. Allowed values: 1..7.")
        endif()
        set(EFFECTIVE_NUMBER "${ARMOR_NUMBER}")
    elseif(DEFINED CONFIG_ARMOR_NUMBER AND NOT "${CONFIG_ARMOR_NUMBER}" STREQUAL "")
        set(EFFECTIVE_NUMBER "${CONFIG_ARMOR_NUMBER}")
    else()
        set(EFFECTIVE_NUMBER "1")
    endif()

    set(_BMP_FILE "../assets/digits/${EFFECTIVE_COLOR}_${EFFECTIVE_NUMBER}.bmp")
    idf_component_register(
        SRCS "main.cpp" "bmp_renderer.cpp"
        INCLUDE_DIRS "."
        REQUIRES esphome__esp-hub75 freertos log heap
        EMBED_FILES "${_BMP_FILE}"
    )
    target_compile_definitions(${COMPONENT_LIB} PRIVATE
        ARMOR_BUILD_EASTER_EGG=0
        ARMOR_BUILD_COLOR_STR=\"${EFFECTIVE_COLOR}\"
        ARMOR_BUILD_NUMBER=${EFFECTIVE_NUMBER}
        ARMOR_BMP_SYM_START=\"_binary_${EFFECTIVE_COLOR}_${EFFECTIVE_NUMBER}_bmp_start\"
        ARMOR_BMP_SYM_END=\"_binary_${EFFECTIVE_COLOR}_${EFFECTIVE_NUMBER}_bmp_end\"
    )
    message(STATUS "Armor Demo Build: STATIC DIGIT (color=${EFFECTIVE_COLOR}, number=${EFFECTIVE_NUMBER})")
else()
    idf_component_register(
        SRCS "main.cpp" "gif_player.cpp"
        INCLUDE_DIRS "."
        REQUIRES esphome__esp-hub75 freertos log heap
        EMBED_FILES "../assets/extra/easter_egg.bin"
    )
    # Link optional components in Pass 2 (Pass 1 early expansion does not see CLI -D overrides)
    foreach(_opt_comp animated_gif esp_timer)
        idf_component_get_property(_opt_lib ${_opt_comp} COMPONENT_LIB)
        target_link_libraries(${COMPONENT_LIB} PRIVATE ${_opt_lib})
    endforeach()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE ARMOR_BUILD_EASTER_EGG=1)
    message(STATUS "Armor Demo Build: SPECIAL MODE")
endif()
