# SPDX-License-Identifier: MPL-2.0
# Compile the shaders with the host compiler shipped in the Android NDK.
find_program(PTB_GLSLC glslc HINTS
    "${CMAKE_ANDROID_NDK}/shader-tools/${CMAKE_ANDROID_NDK_TOOLCHAIN_HOST_TAG}"
    "${ANDROID_NDK}/shader-tools/${ANDROID_HOST_TAG}"
    "${ANDROID_NDK}/shader-tools/linux-x86_64"
    "${ANDROID_NDK}/shader-tools/darwin-x86_64"
    "${ANDROID_NDK}/shader-tools/windows-x86_64"
    NO_CMAKE_FIND_ROOT_PATH REQUIRED)
foreach(stage IN ITEMS vert frag comp)
    set(shader "${CMAKE_CURRENT_LIST_DIR}/orbit.${stage}")
    set(words "${CMAKE_CURRENT_BINARY_DIR}/orbit.${stage}.inc")
    add_custom_command(OUTPUT "${words}"
        COMMAND "${PTB_GLSLC}" -c --target-env=vulkan1.0 -O -mfmt=num "${shader}" -o "${words}"
        DEPENDS "${shader}" VERBATIM)
    target_sources(ptb-panel PRIVATE "${words}")
endforeach()
target_include_directories(ptb-panel PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_sources(ptb-panel PRIVATE "${CMAKE_CURRENT_LIST_DIR}/orbit_renderer.cpp"
                                 "${CMAKE_CURRENT_LIST_DIR}/room_sampler.cpp")
target_compile_definitions(ptb-panel PRIVATE PTB_ORBIT)
