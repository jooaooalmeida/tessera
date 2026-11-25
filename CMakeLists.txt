cmake_minimum_required(VERSION 3.20)
project(tessera VERSION 0.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

get_directory_property(_has_parent PARENT_DIRECTORY)
if(_has_parent)
    set(_top OFF)
else()
    set(_top ON)
endif()

option(TESSERA_BUILD_IMGUI    "Build the vendored Dear ImGui (turn off and provide an 'imgui' target to use your own)" ON)
option(TESSERA_FREETYPE       "Rasterize fonts with FreeType (sharper, recommended)" ON)
option(TESSERA_BUILD_EXAMPLES "Build the demo hosts (GLFW + Metal on macOS, Win32 + DX11 on Windows, GLFW + OpenGL 3 everywhere)" ${_top})
option(TESSERA_EXAMPLE_SDL3   "Also build the SDL3 + OpenGL 3 demo (downloads SDL3)" OFF)
option(TESSERA_BUILD_TESTS    "Build the config codec and smoke tests" ${_top})
option(TESSERA_BUILD_BENCH    "Build the benchmarks (tessera_bench; build it in Release)" ${_top})

set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui)

# --- Dear ImGui -------------------------------------------------------------------------------
if(TESSERA_BUILD_IMGUI)
    add_library(imgui STATIC
        ${IMGUI_DIR}/imgui.cpp
        ${IMGUI_DIR}/imgui_draw.cpp
        ${IMGUI_DIR}/imgui_tables.cpp
        ${IMGUI_DIR}/imgui_widgets.cpp
        ${IMGUI_DIR}/imgui_demo.cpp)
    target_include_directories(imgui PUBLIC ${IMGUI_DIR})
    if(TESSERA_FREETYPE)
        find_package(Freetype QUIET)
        if(Freetype_FOUND)
            target_sources(imgui PRIVATE ${IMGUI_DIR}/misc/freetype/imgui_freetype.cpp)
            target_compile_definitions(imgui PUBLIC IMGUI_ENABLE_FREETYPE)
            target_link_libraries(imgui PUBLIC Freetype::Freetype)
            message(STATUS "tessera: FreeType rasterizer enabled")
        else()
            message(WARNING "tessera: FreeType not found, falling back to stb_truetype (brew install freetype / apt install libfreetype-dev / vcpkg install freetype)")
        endif()
    endif()
endif()

if(NOT TARGET imgui)
    message(FATAL_ERROR "tessera: no 'imgui' target. Enable TESSERA_BUILD_IMGUI or define one before add_subdirectory(tessera).")
endif()

# --- Tessera ----------------------------------------------------------------------------------
# sources by module; tools/amalgamate.py walks the same directories
file(GLOB _ts_lib_sources CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/foundation/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/style/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/runtime/*.cpp)
# Built-in components, overlays and the shell's UI are written like user code (ground rule 2): they
# compile with the public headers only, so reaching for an internal doesn't build.
file(GLOB _ts_component_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/components/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/overlays/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/shell/*.cpp)
add_library(tessera_public_only OBJECT ${_ts_component_sources})
target_include_directories(tessera_public_only PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(tessera_public_only PRIVATE imgui)
add_library(tessera STATIC ${_ts_lib_sources} $<TARGET_OBJECTS:tessera_public_only>)
target_include_directories(tessera
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/third_party ${IMGUI_DIR})
target_link_libraries(tessera PUBLIC imgui)
if(WIN32)
    target_link_libraries(tessera PUBLIC winhttp)   # ts::image fetches pictures with WinHTTP
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(tessera PRIVATE -Wall -Wextra -Wno-unused-parameter)
    target_compile_options(tessera_public_only PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# --- Tests ------------------------------------------------------------------------------------
if(TESSERA_BUILD_TESTS)
    add_executable(tessera_tests tests/config_test.cpp)
    target_link_libraries(tessera_tests PRIVATE tessera)
    target_include_directories(tessera_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    enable_testing()
    add_test(NAME config COMMAND tessera_tests)

    # the single header, regenerated from src/ on every build, and a headless smoke test using it
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_FOUND)
        file(GLOB_RECURSE _ts_sources ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h ${CMAKE_CURRENT_SOURCE_DIR}/include/tessera/*.h)
        add_custom_command(
            OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/single_include/tessera.h
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/amalgamate.py
            DEPENDS ${_ts_sources} ${CMAKE_CURRENT_SOURCE_DIR}/tools/amalgamate.py
            COMMENT "Amalgamating single_include/tessera.h")
        add_custom_target(tessera_single_header DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/single_include/tessera.h)
    endif()
    add_executable(tessera_smoke tests/smoke_test.cpp tests/toolkit_host.cpp tests/component_test.cpp tests/overlay_test.cpp tests/library_test.cpp tests/shell_test.cpp tests/expansion_test.cpp)
    target_link_libraries(tessera_smoke PRIVATE imgui)
    if(WIN32)
        target_link_libraries(tessera_smoke PRIVATE winhttp)
    endif()
    target_include_directories(tessera_smoke PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/single_include)
    if(TARGET tessera_single_header)
        add_dependencies(tessera_smoke tessera_single_header)
    endif()
    add_test(NAME smoke COMMAND tessera_smoke)
    # every public declaration has a doc comment (the headers are the API reference)
    if(Python3_FOUND)
        add_test(NAME api_docs COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_api.py --strict)
    endif()
endif()

# --- Benchmarks -------------------------------------------------------------------------------
# Headless frame times, search, configs and matching: bench/bench.cpp
if(TESSERA_BUILD_BENCH)
    add_executable(tessera_bench bench/bench.cpp)
    target_link_libraries(tessera_bench PRIVATE tessera)
endif()

# --- Demo hosts -------------------------------------------------------------------------------
# All of them share examples/demo.cpp; only the window / renderer setup differs.
function(tessera_demo name)
    add_executable(${name} examples/demo.cpp ${ARGN})
    target_include_directories(${name} PRIVATE ${IMGUI_DIR}/backends ${CMAKE_CURRENT_SOURCE_DIR}/examples)
    target_compile_definitions(${name} PRIVATE TESSERA_EXAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/examples")
    target_link_libraries(${name} PRIVATE tessera)
    # the demo's assets beside the binary, so it runs outside the source tree
    add_custom_command(TARGET ${name} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/examples/lang $<TARGET_FILE_DIR:${name}>/lang
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/examples/assets $<TARGET_FILE_DIR:${name}>/assets)
endfunction()

if(TESSERA_BUILD_EXAMPLES)
    if(APPLE)
        enable_language(OBJC OBJCXX)
    endif()
    include(FetchContent)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(glfw GIT_REPOSITORY https://github.com/glfw/glfw.git GIT_TAG 3.4 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(glfw)

    # GLFW + OpenGL 3: Windows, Linux, macOS
    find_package(OpenGL QUIET)
    if(OpenGL_FOUND)
        tessera_demo(tessera_demo_gl3 examples/glfw_opengl3/main.cpp ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp)
        target_link_libraries(tessera_demo_gl3 PRIVATE glfw OpenGL::GL)
        if(APPLE)
            target_compile_definitions(tessera_demo_gl3 PRIVATE GL_SILENCE_DEPRECATION)
        endif()
    endif()

    # Minimal: the single header dropped into a stock GLFW + OpenGL 3 program (docs/getting-started.md)
    if(OpenGL_FOUND)
        add_executable(tessera_minimal examples/minimal/main.cpp examples/minimal/tessera.cpp
            ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp)
        target_include_directories(tessera_minimal PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/single_include ${IMGUI_DIR}/backends)
        target_link_libraries(tessera_minimal PRIVATE imgui glfw OpenGL::GL)
        if(APPLE)
            target_compile_definitions(tessera_minimal PRIVATE GL_SILENCE_DEPRECATION)
        endif()
        if(TARGET tessera_single_header)
            add_dependencies(tessera_minimal tessera_single_header)
        endif()
    endif()

    # GLFW + Metal: macOS (also has the headless screenshot mode used for the docs)
    if(APPLE)
        tessera_demo(tessera_demo examples/glfw_metal/main.mm ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp ${IMGUI_DIR}/backends/imgui_impl_metal.mm)
        target_link_libraries(tessera_demo PRIVATE glfw
            "-framework Metal" "-framework MetalKit" "-framework QuartzCore" "-framework Cocoa"
            "-framework IOKit" "-framework ImageIO" "-framework CoreGraphics")
        set_source_files_properties(examples/glfw_metal/main.mm ${IMGUI_DIR}/backends/imgui_impl_metal.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    endif()

    # Win32 + Direct3D 11: Windows
    if(WIN32)
        tessera_demo(tessera_demo_dx11 examples/win32_dx11/main.cpp ${IMGUI_DIR}/backends/imgui_impl_win32.cpp ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp)
        target_link_libraries(tessera_demo_dx11 PRIVATE d3d11 dxgi d3dcompiler dwmapi windowscodecs ole32)
    endif()

    # SDL3 + OpenGL 3 (opt-in: downloads and builds SDL3)
    if(TESSERA_EXAMPLE_SDL3 AND OpenGL_FOUND)
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
        set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(SDL3 GIT_REPOSITORY https://github.com/libsdl-org/SDL.git GIT_TAG release-3.2.26 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(SDL3)
        tessera_demo(tessera_demo_sdl3 examples/sdl3_opengl3/main.cpp ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp)
        target_link_libraries(tessera_demo_sdl3 PRIVATE SDL3::SDL3-static OpenGL::GL)
        if(APPLE)
            target_compile_definitions(tessera_demo_sdl3 PRIVATE GL_SILENCE_DEPRECATION)
        endif()
    endif()
endif()
