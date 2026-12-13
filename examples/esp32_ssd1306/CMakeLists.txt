# tinyGraphics on a classic ESP32 driving an I2C SSD1306 OLED.
#   . $IDF_PATH/export.sh   (ESP-IDF v5.5.6 tested)
#   idf.py set-target esp32 && idf.py build
cmake_minimum_required(VERSION 3.16)

set(PROJECT_VER "0.1.0")
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../ports/esp-idf")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# Only build "main" and what it (transitively) requires.
idf_build_set_property(MINIMAL_BUILD ON)
project(tinygraphics_esp32_ssd1306)
