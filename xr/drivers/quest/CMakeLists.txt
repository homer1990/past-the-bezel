# SPDX-License-Identifier: MPL-2.0
# Hinge 3D shares the Quest input bindings. Only Room enables the launcher.
option(PTB_ROOM "Build the Room launcher with camera passthrough" OFF)
add_library(ptb-quest STATIC controls.cpp hands.cpp)
target_link_libraries(ptb-quest PUBLIC ptb-workspace OpenXR::headers PRIVATE OpenXR::openxr_loader log)
target_compile_definitions(ptb-quest PRIVATE XR_USE_PLATFORM_ANDROID)
if(PTB_ORBIT)
    target_sources(ptb-quest PRIVATE environment_depth.cpp)
    set_source_files_properties(hands.cpp PROPERTIES COMPILE_OPTIONS "-O2")
endif()
if(PTB_ROOM)
    target_compile_definitions(ptb-quest PUBLIC PTB_ROOM)
    target_sources(ptb-quest PRIVATE passthrough.cpp board.cpp)
endif()
