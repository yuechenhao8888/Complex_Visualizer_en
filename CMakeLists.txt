cmake_minimum_required(VERSION 3.20)
project(ComplexVisualizer VERSION 2.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(COMPLEX_STATIC_RUNTIME "Link MSVC static runtime (/MT) for single-file distribution" OFF)

if(MSVC)
    add_compile_options(/utf-8)
    if(COMPLEX_STATIC_RUNTIME)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
endif()

find_package(glad CONFIG REQUIRED)
find_package(glfw3 CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)

set(GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(EMBEDDED_SHADER_HEADER "${GENERATED_DIR}/EmbeddedShaders.h")

add_custom_command(
    OUTPUT "${EMBEDDED_SHADER_HEADER}"
    COMMAND ${CMAKE_COMMAND}
        -DVERT_FILE=${CMAKE_CURRENT_SOURCE_DIR}/shaders/complex.vert
        -DFRAG_FILE=${CMAKE_CURRENT_SOURCE_DIR}/shaders/complex.frag
        -DOUT_DIR=${GENERATED_DIR}
        -DOUT_FILE=${EMBEDDED_SHADER_HEADER}
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_shaders.cmake"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/shaders/complex.vert"
        "${CMAKE_CURRENT_SOURCE_DIR}/shaders/complex.frag"
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_shaders.cmake"
    VERBATIM
)

set(SRC_FILES
    "src/main.cpp"
    "src/ComplexParser.h"
    "src/ComplexParser.cpp"
    "src/Localization.h"
    "src/ThirdPartyLicenses.h"
    "${EMBEDDED_SHADER_HEADER}"
)

if(WIN32)
    enable_language(RC)
    list(APPEND SRC_FILES "app.rc")
endif()

add_executable(ComplexVisualizer ${SRC_FILES})
target_include_directories(ComplexVisualizer PRIVATE "${GENERATED_DIR}")

if(MSVC)
    target_link_options(ComplexVisualizer PRIVATE "/SUBSYSTEM:WINDOWS" "/ENTRY:mainCRTStartup")
endif()

target_link_libraries(ComplexVisualizer PRIVATE
    glad::glad
    glfw
    imgui::imgui
)

if(NOT COMPLEX_STATIC_RUNTIME)
    add_custom_target(ComplexVisualizerShaders ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/shaders"
            "$<TARGET_FILE_DIR:ComplexVisualizer>/shaders"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
            "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_LICENSES.txt"
            "$<TARGET_FILE_DIR:ComplexVisualizer>/"
        VERBATIM
    )
    add_dependencies(ComplexVisualizer ComplexVisualizerShaders)
endif()
