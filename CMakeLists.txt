cmake_minimum_required(VERSION 3.25)

project(candinista LANGUAGES C)

# -----------------------------
# Tooling
# -----------------------------
find_package(PkgConfig REQUIRED)

pkg_check_modules(GTK  REQUIRED IMPORTED_TARGET gtk4)
pkg_check_modules(CYAML REQUIRED IMPORTED_TARGET libcyaml)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# -----------------------------
# Shared library
# -----------------------------
add_library(candinsta_shared STATIC
    # Config / serialization
    ${CMAKE_CURRENT_SOURCE_DIR}/config/configuration.c
    ${CMAKE_CURRENT_SOURCE_DIR}/config/cyaml-config.c

    # UI / Cairo panel renderers
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/theme.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/cairo-misc.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/info-panel.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/linear-panel.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/linear-classic.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/linear-vfd.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/linear-analog.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/linear-segmented.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/gps-panel.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/gps-render.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/gps-classic.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/gps-vfd.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/gps-analog.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/text-panel.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/radial-panel.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/radial-classic.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/radial-vfd.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/radial-analog.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/tpms-panel.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/tpms-render.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/tpms-classic.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/tpms-vfd.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/tpms-analog.c

    # Core data model & utilities
    ${CMAKE_CURRENT_SOURCE_DIR}/core/appearance.c
    ${CMAKE_CURRENT_SOURCE_DIR}/core/registers.c
    ${CMAKE_CURRENT_SOURCE_DIR}/core/can-decode.c
    ${CMAKE_CURRENT_SOURCE_DIR}/core/sensor.c
    ${CMAKE_CURRENT_SOURCE_DIR}/core/panel.c
    ${CMAKE_CURRENT_SOURCE_DIR}/core/units.c
    ${CMAKE_CURRENT_SOURCE_DIR}/core/interpolate.c
    ${CMAKE_CURRENT_SOURCE_DIR}/core/datalogging.c
    ${CMAKE_CURRENT_SOURCE_DIR}/core/environ.c
)

target_compile_options(candinsta_shared
    PRIVATE
        $<$<C_COMPILER_ID:GNU,Clang>:-Wall -Wextra>
        $<$<C_COMPILER_ID:MSVC>:/W4>
)

target_link_libraries(candinsta_shared
    PUBLIC
        PkgConfig::GTK
        PkgConfig::CYAML
)

target_include_directories(candinsta_shared
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/config
        ${CMAKE_CURRENT_SOURCE_DIR}/core
        ${CMAKE_CURRENT_SOURCE_DIR}/ui
)

# libm only on Unix-like platforms
if(UNIX)
  target_link_libraries(candinsta_shared PUBLIC m)
endif()

# -----------------------------
# candinista executable
# -----------------------------
add_executable(candinista
    candinista.c
)

target_compile_options(candinista
    PRIVATE
        $<$<C_COMPILER_ID:GNU,Clang>:-Wall -Wextra>
        $<$<C_COMPILER_ID:MSVC>:/W4>
)

target_link_libraries(candinista
    PRIVATE
        candinsta_shared
        PkgConfig::GTK
)

# Headless core regression tests (no display or CAN interface required).
include(CTest)
if(BUILD_TESTING)
    add_executable(test_appearance tests/test_appearance.c core/appearance.c)
    target_include_directories(test_appearance PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)
    add_test(NAME appearance COMMAND test_appearance)
    add_executable(test_logging_policy tests/test_logging_policy.c)
    target_include_directories(test_logging_policy PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)
    add_test(NAME logging_policy COMMAND test_logging_policy)
    add_executable(test_core tests/test_core.c)
    target_link_libraries(test_core PRIVATE candinsta_shared)
    foreach(case raw_limits sensor interpolation registers mask can_frame logging_yaml appearance_yaml palette_render palette_tpms_threshold)
        add_test(NAME core_${case} COMMAND test_core -p /core/${case})
    endforeach()
endif()
