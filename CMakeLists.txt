cmake_minimum_required(VERSION 3.20)
project(kusuite LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Gui Core)
find_package(ALSA REQUIRED)
find_package(ZLIB REQUIRED)

add_executable(kusuite
    src/main.cpp
    src/theme.cpp
    src/protocol.cpp
    src/alsamidi.cpp
    src/preset.cpp
    src/settings.cpp
    src/device.cpp
    src/mainwindow.cpp
    src/controldialog.cpp
    resources.qrc
)

target_link_libraries(kusuite PRIVATE
    Qt6::Widgets Qt6::Gui Qt6::Core
    ALSA::ALSA
    ZLIB::ZLIB
)

target_compile_options(kusuite PRIVATE -Wall -Wextra)

install(TARGETS kusuite RUNTIME DESTINATION bin)
