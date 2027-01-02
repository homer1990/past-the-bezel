# SPDX-License-Identifier: MPL-2.0
find_package(Qt6 REQUIRED COMPONENTS Core DBus)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GST REQUIRED IMPORTED_TARGET gstreamer-1.0 gstreamer-app-1.0 gstreamer-video-1.0)
add_library(ptb-desktop STATIC
    "${CMAKE_CURRENT_LIST_DIR}/capture.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/portal.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/portal.hpp")
set_target_properties(ptb-desktop PROPERTIES AUTOMOC ON)
target_compile_features(ptb-desktop PUBLIC cxx_std_20)
target_include_directories(ptb-desktop PUBLIC "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(ptb-desktop PUBLIC Qt6::Core Qt6::DBus PkgConfig::GST)
