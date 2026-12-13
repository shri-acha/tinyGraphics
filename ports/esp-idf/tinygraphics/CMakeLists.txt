# ESP-IDF component: tinyGraphics core + portable display backend + SSD1306
# driver + the ESP-IDF I2C transport. Add the parent directory to
# EXTRA_COMPONENT_DIRS and depend on "tinygraphics".
#
# Sources are listed explicitly: no desktop (GLFW/OpenGL), WebAssembly or
# fast_obj code is compiled. TINY_NO_GLFW / TINY_NO_FAST_OBJ are exported so
# dependents see the same headers.
set(TG_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../..")

idf_component_register(
    SRCS
        "${TG_ROOT}/graphics.c"
        "${TG_ROOT}/scene_context.c"
        "${TG_ROOT}/src/_graphics.c"
        "${TG_ROOT}/src/2D/_circle.c"
        "${TG_ROOT}/src/2D/circle.c"
        "${TG_ROOT}/src/2D/_line.c"
        "${TG_ROOT}/src/2D/line.c"
        "${TG_ROOT}/src/2D/_point.c"
        "${TG_ROOT}/src/2D/point.c"
        "${TG_ROOT}/src/2D/_triangle.c"
        "${TG_ROOT}/src/2D/triangle.c"
        "${TG_ROOT}/src/3D/_circle.c"
        "${TG_ROOT}/src/3D/circle.c"
        "${TG_ROOT}/src/3D/_line.c"
        "${TG_ROOT}/src/3D/line.c"
        "${TG_ROOT}/src/3D/_point.c"
        "${TG_ROOT}/src/3D/point.c"
        "${TG_ROOT}/src/3D/_triangle.c"
        "${TG_ROOT}/src/3D/triangle.c"
        "${TG_ROOT}/src/events/events.c"
        "${TG_ROOT}/src/math/tiny_math.c"
        "${TG_ROOT}/src/utils/utils.c"
        "${TG_ROOT}/src/window/window.c"
        "${TG_ROOT}/src/window/display_backend.c"
        "${TG_ROOT}/src/display/ssd1306.c"
        "tiny_esp32_i2c.c"
    INCLUDE_DIRS
        "${TG_ROOT}"
        "${TG_ROOT}/src/display"
        "include"
    REQUIRES
        esp_driver_i2c
    PRIV_REQUIRES
        esp_driver_gpio
)

target_compile_definitions(${COMPONENT_LIB} PUBLIC TINY_NO_GLFW TINY_NO_FAST_OBJ)

# Pre-existing renderer code (src/_graphics.c newTriangleObject) trips IDF's
# -Werror=missing-braces. Keep it visible as a warning for that file only;
# behaviour is unchanged from the desktop builds.
set_source_files_properties("${TG_ROOT}/src/_graphics.c"
    PROPERTIES COMPILE_OPTIONS "-Wno-error=missing-braces")
