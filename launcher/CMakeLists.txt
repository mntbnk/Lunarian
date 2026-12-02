cmake_minimum_required(VERSION 3.20)
project(LunarianLauncher VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(FF4_RUNNER_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../runner/src")

add_library(ff4_launcher_core STATIC
    src/iso_inspect.cpp
    src/wic_png.cpp
    src/setup_pipeline.cpp
    src/launcher_ui.cpp
    "${FF4_RUNNER_SRC}/kernel/iso_image.cpp"
    "${FF4_RUNNER_SRC}/platform/host_options.cpp"
)
target_include_directories(ff4_launcher_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${FF4_RUNNER_SRC}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../external/framework-1/include"
)
if(WIN32)
    target_link_libraries(ff4_launcher_core PUBLIC
        user32 gdi32 comdlg32 shell32 ole32 windowscodecs
    )
endif()
if(MSVC)
    target_compile_options(ff4_launcher_core PRIVATE /O2 /W4 /permissive- /EHsc)
else()
    target_compile_options(ff4_launcher_core PRIVATE -O2 -Wall -Wextra -Wpedantic)
endif()

add_executable(Lunarian WIN32 src/main.cpp)
target_link_libraries(Lunarian PRIVATE ff4_launcher_core)
if(MSVC)
    target_compile_options(Lunarian PRIVATE /O2 /W4 /permissive- /EHsc)
    target_link_options(Lunarian PRIVATE /ENTRY:mainCRTStartup)
else()
    target_compile_options(Lunarian PRIVATE -O2 -Wall -Wextra -Wpedantic)
endif()

add_executable(test_launcher tests/test_launcher.cpp)
target_link_libraries(test_launcher PRIVATE ff4_launcher_core)
if(MSVC)
    target_compile_options(test_launcher PRIVATE /O2 /W4 /permissive- /EHsc)
else()
    target_compile_options(test_launcher PRIVATE -O2 -Wall -Wextra -Wpedantic)
endif()
