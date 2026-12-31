cmake_minimum_required(VERSION 3.20)

project(Kizami VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(qtermwidget6 REQUIRED)

add_executable(kizami
    src/main.cpp
)

target_link_libraries(kizami PRIVATE
    Qt6::Widgets
    qtermwidget6
)