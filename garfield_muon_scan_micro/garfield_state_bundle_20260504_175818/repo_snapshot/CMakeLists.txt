cmake_minimum_required(VERSION 3.16)

project(garfield_cosmic_scope_scan
  VERSION 0.1.0
  DESCRIPTION "Garfield++ cosmic-muon single-wire scope-visibility scan"
  LANGUAGES CXX)

# -----------------------------
# Global build configuration
# -----------------------------
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(GCSS_STRICT_WARNINGS "Enable strict compiler warnings" ON)
option(GCSS_ENABLE_LTO "Enable link-time optimization in Release builds if supported" OFF)
option(GCSS_USE_MT_ENGINE "Build garfield_cosmic_scope_scan with sim_engine_MT.cc" ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(GNUInstallDirs)
include(CheckIPOSupported)

# -----------------------------
# Dependencies
# -----------------------------
find_package(ROOT REQUIRED COMPONENTS Core Hist Graf Gpad Tree RIO)

# Garfield++ does not always ship a modern CMake package config on lxplus-style setups.
# Prefer a config package if available; otherwise fall back to GARFIELD_HOME discovery.
find_package(Garfield QUIET CONFIG)

if(Garfield_FOUND)
  message(STATUS "Found Garfield via CMake package configuration.")
else()
  message(STATUS "Garfield CMake package not found; trying GARFIELD_HOME/manual discovery.")
  if(DEFINED ENV{GARFIELD_HOME})
    set(GARFIELD_HOME "$ENV{GARFIELD_HOME}")
  endif()

  find_path(GARFIELD_INCLUDE_DIR
    NAMES Garfield/MediumMagboltz.hh
    HINTS
      ${GARFIELD_HOME}/Include
      ${GARFIELD_HOME}/include
      /usr/include
      /usr/local/include)

  find_library(GARFIELD_LIBRARY
    NAMES Garfield Garfieldpp libGarfield
    HINTS
      ${GARFIELD_HOME}/Build
      ${GARFIELD_HOME}/build
      ${GARFIELD_HOME}/lib
      /usr/lib
      /usr/local/lib)

  if(NOT GARFIELD_INCLUDE_DIR OR NOT GARFIELD_LIBRARY)
    message(FATAL_ERROR
      "Could not find Garfield++. Set GARFIELD_HOME or provide a Garfield CMake package.")
  endif()

  add_library(Garfield::Garfield UNKNOWN IMPORTED)
  set_target_properties(Garfield::Garfield PROPERTIES
    IMPORTED_LOCATION "${GARFIELD_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${GARFIELD_INCLUDE_DIR}")
endif()

if(GCSS_USE_MT_ENGINE)
  find_package(OpenMP REQUIRED)
endif()

# Field debug visualizer now also uses OpenMP for field-map rasterization.
find_package(OpenMP REQUIRED)

# -----------------------------
# Compiler warnings
# -----------------------------
function(gcss_apply_warnings target_name)
  if(NOT GCSS_STRICT_WARNINGS)
    return()
  endif()

  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${target_name} PRIVATE
      -Wall
      -Wextra
      -Wpedantic
      -Wshadow
      -Wconversion
      -Wsign-conversion
      -Wnon-virtual-dtor
      -Wold-style-cast
      -Woverloaded-virtual
      -Wnull-dereference
      -Wdouble-promotion
      -Wformat=2
      -Wimplicit-fallthrough)
  elseif(MSVC)
    target_compile_options(${target_name} PRIVATE
      /W4
      /permissive-)
  endif()
endfunction()

# -----------------------------
# Engine source selection
# -----------------------------
if(GCSS_USE_MT_ENGINE)
  set(GCSS_SIM_ENGINE_SOURCE src/sim_engine_MT.cc)
else()
  set(GCSS_SIM_ENGINE_SOURCE src/sim_engine.cc)
endif()

# -----------------------------
# Main scan executable
# -----------------------------
add_executable(garfield_cosmic_scope_scan
  src/presets.cc
  src/io.cc
  src/scope_model.cc
  ${GCSS_SIM_ENGINE_SOURCE}
  src/garfield_cosmic_scope_scan.cc)

target_include_directories(garfield_cosmic_scope_scan
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(garfield_cosmic_scope_scan
  PRIVATE
    Garfield::Garfield
    ROOT::Core
    ROOT::Hist
    ROOT::Graf
    ROOT::Gpad
    ROOT::Tree
    ROOT::RIO)

if(GCSS_USE_MT_ENGINE)
  target_link_libraries(garfield_cosmic_scope_scan PRIVATE OpenMP::OpenMP_CXX)
  target_compile_definitions(garfield_cosmic_scope_scan PRIVATE GCSS_USE_MT_ENGINE=1)
else()
  target_compile_definitions(garfield_cosmic_scope_scan PRIVATE GCSS_USE_MT_ENGINE=0)
endif()

target_compile_definitions(garfield_cosmic_scope_scan
  PRIVATE
    GCSS_PROJECT_NAME="${PROJECT_NAME}"
    GCSS_PROJECT_VERSION="${PROJECT_VERSION}")

set_target_properties(garfield_cosmic_scope_scan PROPERTIES
  POSITION_INDEPENDENT_CODE ON)

gcss_apply_warnings(garfield_cosmic_scope_scan)

if(GCSS_ENABLE_LTO AND CMAKE_BUILD_TYPE STREQUAL "Release")
  check_ipo_supported(RESULT ipo_supported OUTPUT ipo_error)
  if(ipo_supported)
    set_property(TARGET garfield_cosmic_scope_scan PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
  else()
    message(WARNING "IPO/LTO requested but not supported: ${ipo_error}")
  endif()
endif()

# -----------------------------
# Standalone gas-table builder
# -----------------------------
add_executable(build_gas_table
  src/gas_table_config.cc
  src/build_gas_table.cc)

target_include_directories(build_gas_table
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(build_gas_table
  PRIVATE
    Garfield::Garfield
    ROOT::Core
    ROOT::Hist
    ROOT::Graf
    ROOT::Gpad
    ROOT::Tree
    ROOT::RIO)

target_compile_definitions(build_gas_table
  PRIVATE
    GCSS_PROJECT_NAME="${PROJECT_NAME}"
    GCSS_PROJECT_VERSION="${PROJECT_VERSION}")

set_target_properties(build_gas_table PROPERTIES
  POSITION_INDEPENDENT_CODE ON)

gcss_apply_warnings(build_gas_table)

if(GCSS_ENABLE_LTO AND CMAKE_BUILD_TYPE STREQUAL "Release")
  check_ipo_supported(RESULT ipo_supported OUTPUT ipo_error)
  if(ipo_supported)
    set_property(TARGET build_gas_table PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
  else()
    message(WARNING "IPO/LTO requested but not supported: ${ipo_error}")
  endif()
endif()

# -----------------------------
# Field / drift debug visualizer
# -----------------------------
add_executable(field_debug_visualizer
  src/presets.cc
  src/field_debug_visualizer.cc)

target_include_directories(field_debug_visualizer
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(field_debug_visualizer
  PRIVATE
    Garfield::Garfield
    ROOT::Core
    ROOT::Hist
    ROOT::Graf
    ROOT::Gpad
    ROOT::Tree
    ROOT::RIO
    OpenMP::OpenMP_CXX)

target_compile_definitions(field_debug_visualizer
  PRIVATE
    GCSS_PROJECT_NAME="${PROJECT_NAME}"
    GCSS_PROJECT_VERSION="${PROJECT_VERSION}")

set_target_properties(field_debug_visualizer PROPERTIES
  POSITION_INDEPENDENT_CODE ON)

gcss_apply_warnings(field_debug_visualizer)

if(GCSS_ENABLE_LTO AND CMAKE_BUILD_TYPE STREQUAL "Release")
  check_ipo_supported(RESULT ipo_supported OUTPUT ipo_error)
  if(ipo_supported)
    set_property(TARGET field_debug_visualizer PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
  else()
    message(WARNING "IPO/LTO requested but not supported: ${ipo_error}")
  endif()
endif()

# -----------------------------
# Single-point signal debug tool
# -----------------------------
add_executable(signal_debug_point
  src/signal_debug_point.cc)

target_include_directories(signal_debug_point
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(signal_debug_point
  PRIVATE
    Garfield::Garfield
    ROOT::Core
    ROOT::Hist
    ROOT::Graf
    ROOT::Gpad
    ROOT::Tree
    ROOT::RIO)

target_compile_definitions(signal_debug_point
  PRIVATE
    GCSS_PROJECT_NAME="${PROJECT_NAME}"
    GCSS_PROJECT_VERSION="${PROJECT_VERSION}")

set_target_properties(signal_debug_point PROPERTIES
  POSITION_INDEPENDENT_CODE ON)

gcss_apply_warnings(signal_debug_point)

if(GCSS_ENABLE_LTO AND CMAKE_BUILD_TYPE STREQUAL "Release")
  check_ipo_supported(RESULT ipo_supported OUTPUT ipo_error)
  if(ipo_supported)
    set_property(TARGET signal_debug_point PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
  else()
    message(WARNING "IPO/LTO requested but not supported: ${ipo_error}")
  endif()
endif()

# -----------------------------
# IDEA response-map tool
# -----------------------------
add_executable(idea_response_map
  src/presets.cc
  src/idea_response_map.cc)

target_include_directories(idea_response_map
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(idea_response_map
  PRIVATE
    Garfield::Garfield
    ROOT::Core
    ROOT::Hist
    ROOT::Graf
    ROOT::Gpad
    ROOT::Tree
    ROOT::RIO)

target_compile_definitions(idea_response_map
  PRIVATE
    GCSS_PROJECT_NAME="${PROJECT_NAME}"
    GCSS_PROJECT_VERSION="${PROJECT_VERSION}")

set_target_properties(idea_response_map PROPERTIES
  POSITION_INDEPENDENT_CODE ON)

gcss_apply_warnings(idea_response_map)

if(GCSS_ENABLE_LTO AND CMAKE_BUILD_TYPE STREQUAL "Release")
  check_ipo_supported(RESULT ipo_supported OUTPUT ipo_error)
  if(ipo_supported)
    set_property(TARGET idea_response_map PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
  else()
    message(WARNING "IPO/LTO requested but not supported: ${ipo_error}")
  endif()
endif()

# -----------------------------
# RPATH handling for lxplus-like environments
# -----------------------------
set_target_properties(garfield_cosmic_scope_scan PROPERTIES
  BUILD_RPATH_USE_ORIGIN TRUE
  INSTALL_RPATH_USE_LINK_PATH TRUE)

set_target_properties(build_gas_table PROPERTIES
  BUILD_RPATH_USE_ORIGIN TRUE
  INSTALL_RPATH_USE_LINK_PATH TRUE)

set_target_properties(field_debug_visualizer PROPERTIES
  BUILD_RPATH_USE_ORIGIN TRUE
  INSTALL_RPATH_USE_LINK_PATH TRUE)

set_target_properties(signal_debug_point PROPERTIES
  BUILD_RPATH_USE_ORIGIN TRUE
  INSTALL_RPATH_USE_LINK_PATH TRUE)

set_target_properties(idea_response_map PROPERTIES
  BUILD_RPATH_USE_ORIGIN TRUE
  INSTALL_RPATH_USE_LINK_PATH TRUE)

# -----------------------------
# Install rules
# -----------------------------
install(TARGETS
  garfield_cosmic_scope_scan
  build_gas_table
  field_debug_visualizer
  signal_debug_point
  idea_response_map
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

install(FILES
  README.md
  DESTINATION ${CMAKE_INSTALL_DOCDIR})

install(DIRECTORY docs/
  DESTINATION ${CMAKE_INSTALL_DOCDIR}/docs
  FILES_MATCHING PATTERN "*.md")

install(DIRECTORY scripts/
  DESTINATION ${CMAKE_INSTALL_DATADIR}/${PROJECT_NAME}/scripts
  FILES_MATCHING
    PATTERN "*.sh"
    PATTERN "*.py")

# -----------------------------
# Build summary
# -----------------------------
message(STATUS "============================================================")
message(STATUS "Project:            ${PROJECT_NAME}")
message(STATUS "Version:            ${PROJECT_VERSION}")
message(STATUS "Build type:         ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ standard:       ${CMAKE_CXX_STANDARD}")
message(STATUS "Strict warnings:    ${GCSS_STRICT_WARNINGS}")
message(STATUS "Enable LTO:         ${GCSS_ENABLE_LTO}")
message(STATUS "Use MT engine:      ${GCSS_USE_MT_ENGINE}")
if(GCSS_USE_MT_ENGINE)
  message(STATUS "OpenMP found:       ${OpenMP_CXX_FOUND}")
  message(STATUS "OpenMP CXX flags:   ${OpenMP_CXX_FLAGS}")
endif()
if(Garfield_FOUND)
  message(STATUS "Garfield source:    CMake package")
else()
  message(STATUS "Garfield include:   ${GARFIELD_INCLUDE_DIR}")
  message(STATUS "Garfield library:   ${GARFIELD_LIBRARY}")
endif()
message(STATUS "ROOT version:       ${ROOT_VERSION}")
message(STATUS "Engine source:      ${GCSS_SIM_ENGINE_SOURCE}")
message(STATUS "Executables:        garfield_cosmic_scope_scan, build_gas_table, field_debug_visualizer, signal_debug_point, idea_response_map")
message(STATUS "============================================================")