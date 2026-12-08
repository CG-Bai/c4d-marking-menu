cmake_minimum_required(VERSION 3.20)
project(c4d_marking_menu_installer LANGUAGES CXX RC)

if(NOT DEFINED INSTALLER_PAYLOAD_PATH OR NOT EXISTS "${INSTALLER_PAYLOAD_PATH}")
    message(FATAL_ERROR "INSTALLER_PAYLOAD_PATH must point to an existing payload.bin file")
endif()

if(NOT DEFINED INSTALLER_ICON_PATH OR NOT EXISTS "${INSTALLER_ICON_PATH}")
    message(FATAL_ERROR "INSTALLER_ICON_PATH must point to an existing installer.ico file")
endif()

if(NOT DEFINED VER_STRING)
    set(VER_STRING "0.0.0")
endif()

string(REPLACE "." ";" _ver_parts "${VER_STRING}")
list(LENGTH _ver_parts _ver_len)
if(_ver_len GREATER_EQUAL 3)
    list(GET _ver_parts 0 VER_MAJOR)
    list(GET _ver_parts 1 VER_MINOR)
    list(GET _ver_parts 2 VER_PATCH)
else()
    set(VER_MAJOR 0)
    set(VER_MINOR 0)
    set(VER_PATCH 0)
endif()

set(GENERATED_RC "${CMAKE_CURRENT_BINARY_DIR}/installer.rc")
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/source/installer.rc.in"
    "${GENERATED_RC}"
    @ONLY
)
set_source_files_properties("${GENERATED_RC}" PROPERTIES
    OBJECT_DEPENDS "${INSTALLER_PAYLOAD_PATH};${INSTALLER_ICON_PATH}"
)

add_executable(C4DMarkingMenuSetup WIN32
    source/installer_app.cpp
    source/installer_core.h
    source/c4d_detector.h
    source/resource.h
    "${GENERATED_RC}"
)

target_compile_features(C4DMarkingMenuSetup PRIVATE cxx_std_20)
target_compile_definitions(C4DMarkingMenuSetup PRIVATE UNICODE _UNICODE)
target_include_directories(C4DMarkingMenuSetup PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/source"
)

if(MSVC)
    target_compile_options(C4DMarkingMenuSetup PRIVATE /utf-8 /W4 /MT)
    set_property(TARGET C4DMarkingMenuSetup PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
    target_link_options(C4DMarkingMenuSetup PRIVATE
        "/MANIFEST:EMBED"
        "/MANIFESTUAC:NO"
        "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/source/installer.manifest"
    )
endif()

target_link_libraries(C4DMarkingMenuSetup PRIVATE
    cabinet
    comctl32
    dwmapi
    gdi32
    gdiplus
    ole32
    shell32
    user32
    version
)

set_target_properties(C4DMarkingMenuSetup PROPERTIES
    OUTPUT_NAME "C4D-Marking-Menu-Setup"
)
