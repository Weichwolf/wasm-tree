cmake_minimum_required(VERSION 3.20)
project(wasm_tree C)

if(NOT EMSCRIPTEN)
    message(FATAL_ERROR
        "Bitte mit emcmake konfigurieren:\n"
        "  emcmake cmake -B build -G Ninja\n"
        "  cmake --build build")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# WebGL2-Frontend: Kern (Mesh + Extrusionswachstum + Renderer) + WASM-App.
add_executable(index
    src/platform/wasm_app.c
    src/core/mesh.c
    src/core/mesh_grow.c
    src/core/leaf_gen.c
    src/core/species.c
    src/render/render.c)

target_include_directories(index PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/core
    ${CMAKE_SOURCE_DIR}/src/render)

target_compile_options(index PRIVATE "-sUSE_SDL=3")

target_link_options(index PRIVATE
    "-sUSE_SDL=3"
    "-sFULL_ES3"
    "-sMIN_WEBGL_VERSION=2"
    "-sMAX_WEBGL_VERSION=2"
    "-sALLOW_MEMORY_GROWTH=1"
    "--preload-file=${CMAKE_SOURCE_DIR}/species@/species"
    "--shell-file=${CMAKE_SOURCE_DIR}/shell/shell.html")

set_target_properties(index PROPERTIES SUFFIX ".html")
