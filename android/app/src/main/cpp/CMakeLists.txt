cmake_minimum_required(VERSION 3.22.1)
project(biolab C)

# GAME_ROOT is the repository root; passed in from app/build.gradle
if(NOT GAME_ROOT)
    get_filename_component(GAME_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../.." ABSOLUTE)
endif()

# Same as the Makefile: every .c file in src/. The engine itself is pulled in
# by src/high_impact.c as a unity build.
file(GLOB_RECURSE GAME_SRC CONFIGURE_DEPENDS "${GAME_ROOT}/src/*.c")

add_library(biolab SHARED ${GAME_SRC})

set_target_properties(biolab PROPERTIES
    C_STANDARD 99
    C_EXTENSIONS ON
)

target_compile_definitions(biolab PRIVATE PLATFORM_SOKOL RENDER_GL)

target_compile_options(biolab PRIVATE
    -Wall -Wno-unused-variable -Wno-unused-function
    # Route the engine's printf() (used by die() / error_if()) to logcat
    -include "${CMAKE_CURRENT_SOURCE_DIR}/android_log.h"
)

target_link_libraries(biolab PRIVATE android log EGL GLESv3 aaudio m)
