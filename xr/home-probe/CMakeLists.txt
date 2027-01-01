# SPDX-License-Identifier: MPL-2.0
cmake_minimum_required(VERSION 3.22)
project(PastTheBezelHomeProbe LANGUAGES CXX)

find_package(OpenXR REQUIRED CONFIG)
add_library(ptb_probe SHARED src/main/cpp/probe.cpp)
target_compile_features(ptb_probe PRIVATE cxx_std_20)
target_compile_definitions(ptb_probe PRIVATE XR_USE_PLATFORM_ANDROID)
target_link_libraries(ptb_probe PRIVATE OpenXR::openxr_loader OpenXR::headers)
