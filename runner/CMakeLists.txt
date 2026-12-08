cmake_minimum_required(VERSION 3.20)
project(FF4RecompRunner VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(FF4_GENERATED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../local/auto-generated" CACHE PATH
    "Directory containing psp_recomp --auto generated C++ translation units")
set(FF4_GENERATED_OPT_LEVEL "1" CACHE STRING
    "Optimization level for generated AOT translation units (0, 1, 2, or 3)")
option(FF4_PRODUCTION_FASTPATHS
    "Enable psprecomp production AOT fastpaths and assume no memory write watches" ON)

if(NOT EXISTS "${FF4_GENERATED_DIR}/generated_registry.cpp")
    message(FATAL_ERROR
        "Generated AOT files not found in ${FF4_GENERATED_DIR}. "
        "Run psp_recomp <main.elf> --auto ${FF4_GENERATED_DIR} 0x08804000 0x4000 first.")
endif()

set(PSPRECOMP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(PSPRECOMP_BUILD_PROFILE_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(
    "${CMAKE_CURRENT_SOURCE_DIR}/../external/framework-1"
    "${CMAKE_CURRENT_BINARY_DIR}/framework"
    EXCLUDE_FROM_ALL
)

file(GLOB FF4_GENERATED_SOURCES CONFIGURE_DEPENDS
    "${FF4_GENERATED_DIR}/generated_unit_*.cpp"
    "${FF4_GENERATED_DIR}/generated_registry.cpp"
)

add_library(ff4_recomp_generated STATIC ${FF4_GENERATED_SOURCES})
target_link_libraries(ff4_recomp_generated PUBLIC psprecomp_core)
target_include_directories(ff4_recomp_generated PRIVATE "${FF4_GENERATED_DIR}")
if(FF4_PRODUCTION_FASTPATHS)
    target_compile_definitions(ff4_recomp_generated PRIVATE
        PSPRECOMP_AOT_PRODUCTION_FASTPATHS
        PSPRECOMP_AOT_ASSUME_NO_WRITE_WATCH
    )
endif()
if(MSVC)
    target_compile_options(ff4_recomp_generated PRIVATE /O${FF4_GENERATED_OPT_LEVEL} /bigobj)
else()
    target_compile_options(ff4_recomp_generated PRIVATE
        -O${FF4_GENERATED_OPT_LEVEL}
        -g0
        -fno-rtti
        -fno-exceptions
        -Wno-unused-variable
        -Wno-unused-parameter
        -Wno-unused-label
    )
endif()

add_library(ff4_recomp_gpu STATIC
    src/gpu/texture_decode.cpp
    src/gpu/software_rasterizer.cpp
    src/gpu/d3d11_ge_backend.cpp
    src/gpu/ge_processor.cpp
    src/gpu/framebuffer_capture.cpp
)
target_include_directories(ff4_recomp_gpu PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(ff4_recomp_gpu PUBLIC psprecomp_core)
if(MSVC)
    target_compile_options(ff4_recomp_gpu PRIVATE /O2 /W4 /permissive- /EHsc)
else()
    target_compile_options(ff4_recomp_gpu PRIVATE -O2 -Wall -Wextra -Wpedantic)
endif()

add_executable(test_gpu tests/test_gpu.cpp)
target_link_libraries(test_gpu PRIVATE ff4_recomp_gpu)
if(MSVC)
    target_compile_options(test_gpu PRIVATE /O2 /W4 /permissive- /EHsc)
else()
    target_compile_options(test_gpu PRIVATE -O2 -Wall -Wextra -Wpedantic)
endif()

set(AT3_STANDALONE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../external/framework-4/third_party/at3_standalone")
add_library(at3_standalone STATIC
    "${AT3_STANDALONE_DIR}/atrac.cpp"
    "${AT3_STANDALONE_DIR}/atrac3.cpp"
    "${AT3_STANDALONE_DIR}/atrac3plus.cpp"
    "${AT3_STANDALONE_DIR}/atrac3plusdec.cpp"
    "${AT3_STANDALONE_DIR}/atrac3plusdsp.cpp"
    "${AT3_STANDALONE_DIR}/get_bits.cpp"
    "${AT3_STANDALONE_DIR}/compat.cpp"
    "${AT3_STANDALONE_DIR}/fft.cpp"
    "${AT3_STANDALONE_DIR}/mem.cpp"
)
target_include_directories(at3_standalone PUBLIC "${AT3_STANDALONE_DIR}")
if(MSVC)
    target_compile_options(at3_standalone PRIVATE /O2 /W0)
else()
    target_compile_options(at3_standalone PRIVATE -O2 -w)
endif()

add_library(ff4_recomp_audio STATIC
    src/audio/sas_engine.cpp
    src/audio/atrac_engine.cpp
    src/platform/audio_output.cpp
)
target_include_directories(ff4_recomp_audio PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/../scripts"
)
target_link_libraries(ff4_recomp_audio PUBLIC psprecomp_core at3_standalone)
if(WIN32)
    target_link_libraries(ff4_recomp_audio PUBLIC winmm)
endif()
if(MSVC)
    target_compile_options(ff4_recomp_audio PRIVATE /O2 /W4 /permissive- /EHsc)
else()
    target_compile_options(ff4_recomp_audio PRIVATE -O2 -Wall -Wextra -Wpedantic)
endif()

add_executable(test_audio tests/test_audio.cpp)
target_link_libraries(test_audio PRIVATE ff4_recomp_audio)
if(MSVC)
    target_compile_options(test_audio PRIVATE /O2 /W4 /permissive- /EHsc)
else()
    target_compile_options(test_audio PRIVATE -O2 -Wall -Wextra -Wpedantic)
endif()

add_executable(test_utility
    tests/test_utility.cpp
    src/hle/utility_store.cpp
    src/platform/host_options.cpp
    src/platform/overlay_menu.cpp
    src/platform/sharp_scaler.cpp
    src/qol/gameplay_boosts.cpp
)
target_include_directories(test_utility PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(test_utility PRIVATE psprecomp_core)
if(MSVC)
    target_compile_options(test_utility PRIVATE /O2 /W4 /permissive- /EHsc)
else()
    target_compile_options(test_utility PRIVATE -O2 -Wall -Wextra -Wpedantic)
endif()

add_library(ff4_recomp_movie STATIC
    src/movie/psmf_demuxer.cpp
    src/movie/h264_decoder.cpp
    src/movie/psmf_player.cpp
)
target_include_directories(ff4_recomp_movie PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(ff4_recomp_movie PUBLIC at3_standalone)
if(WIN32)
    target_link_libraries(ff4_recomp_movie PUBLIC mfplat ole32)
endif()
if(MSVC)
    target_compile_options(ff4_recomp_movie PRIVATE /O2 /W4 /permissive- /EHsc)
else()
    target_compile_options(ff4_recomp_movie PRIVATE -O2 -Wall -Wextra -Wpedantic)
endif()

add_executable(test_psmf tests/test_psmf.cpp)
target_link_libraries(test_psmf PRIVATE ff4_recomp_movie)
if(MSVC)
    target_compile_options(test_psmf PRIVATE /O2 /W4 /permissive- /EHsc)
else()
    target_compile_options(test_psmf PRIVATE -O2 -Wall -Wextra -Wpedantic)
endif()

add_library(ff4_recomp_host STATIC
    src/kernel/kernel.cpp
    src/kernel/iso_image.cpp
    src/hle/hle_common.cpp
    src/hle/hle_threadman.cpp
    src/hle/hle_sysmem.cpp
    src/hle/hle_io.cpp
    src/hle/hle_system.cpp
    src/hle/utility_store.cpp
    src/hle/hle_utility.cpp
    src/hle/hle_media.cpp
    src/hle/hle_audio.cpp
    src/hle/hle_psmf.cpp
    src/platform/host_options.cpp
    src/platform/overlay_menu.cpp
    src/platform/sharp_scaler.cpp
    src/platform/display_window.cpp
    src/qol/gameplay_boosts.cpp
    src/profile.cpp
    src/main.cpp
)
target_include_directories(ff4_recomp_host PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(ff4_recomp_host PUBLIC ff4_recomp_gpu ff4_recomp_audio ff4_recomp_movie psprecomp_core)
if(MSVC)
    target_compile_options(ff4_recomp_host PRIVATE /O2 /W4 /permissive- /EHsc)
else()
    target_compile_options(ff4_recomp_host PRIVATE -O2 -Wall -Wextra -Wpedantic)
endif()

add_executable(lunarian_runtime src/runner_entry_stub.cpp)
target_link_libraries(lunarian_runtime PRIVATE ff4_recomp_host ff4_recomp_generated)
if(WIN32)
    target_link_libraries(lunarian_runtime PRIVATE user32 gdi32 shell32 winmm mfplat ole32)
endif()

if(MSVC)
    target_compile_options(lunarian_runtime PRIVATE /W4 /permissive- /EHsc)
    target_link_options(lunarian_runtime PRIVATE /STACK:67108864)
else()
    target_compile_options(lunarian_runtime PRIVATE -O2 -Wall -Wextra -Wpedantic)
    if(MINGW)
        target_link_options(lunarian_runtime PRIVATE -Wl,--stack,67108864)
    endif()
endif()
