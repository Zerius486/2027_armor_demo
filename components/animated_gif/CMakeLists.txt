idf_component_register(
    SRCS "AnimatedGIF.cpp"
    INCLUDE_DIRS "."
    REQUIRES esp_timer freertos
)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -include "${CMAKE_CURRENT_LIST_DIR}/animated_gif_port.h"
    -Wno-comment
    -Wno-unused-function
    -Wno-unused-variable
    -Wno-unused-but-set-variable
    -Wno-sign-compare
    -Wno-maybe-uninitialized
)
