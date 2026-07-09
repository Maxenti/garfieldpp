cmake_minimum_required(VERSION 3.18)
project(garfield_three_wire_scan CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ROOT REQUIRED COMPONENTS Core RIO Tree Hist Graf)
message(STATUS "ROOT version: ${ROOT_VERSION}")

# Garfield++ from your install:
# pass -DGarfield_DIR=$GARFIELD_HOME/install/lib/cmake/Garfield
find_package(Garfield REQUIRED)

include(CheckIncludeFileCXX)
check_include_file_cxx("Garfield/TrackHeed.hh" HAS_GARFIELD_TRACKHEED_H)
message(STATUS "HAS_GARFIELD_TRACKHEED_H = ${HAS_GARFIELD_TRACKHEED_H}")

# Make sure our local headers (common.hh and new headers in src/) are visible.
# This is important for:
#   - src/scope_response.hh
#   - src/beta_track_model.hh
include_directories(
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# Old/original scan (kept for reference / comparison)
add_executable(three_wire_scanOLD
  src/three_wire_scan.cc
)
target_link_libraries(three_wire_scanOLD PRIVATE
  Garfield::Garfield
  ROOT::Core ROOT::RIO ROOT::Tree ROOT::Hist ROOT::Graf
)

# New Option A scan (single-electron, updated)
add_executable(three_wire_scan
  src/scan.cc
)
target_link_libraries(three_wire_scan PRIVATE
  Garfield::Garfield
  ROOT::Core ROOT::RIO ROOT::Tree ROOT::Hist ROOT::Graf
)

# New Option B scan (synthetic cluster model + beta-like placement + scope model)
add_executable(three_wire_synth_scan
  src/synth_scan.cc
)
target_link_libraries(three_wire_synth_scan PRIVATE
  Garfield::Garfield
  ROOT::Core ROOT::RIO ROOT::Tree ROOT::Hist ROOT::Graf
)

# TrackHeed build (only if header exists)
if(HAS_GARFIELD_TRACKHEED_H)
  add_executable(three_wire_trackheed
    src/three_wire_trackheed.cc
  )
  target_compile_definitions(three_wire_trackheed PRIVATE HAS_GARFIELD_TRACKHEED=1)
  target_link_libraries(three_wire_trackheed PRIVATE
    Garfield::Garfield
    ROOT::Core ROOT::RIO ROOT::Tree ROOT::Hist ROOT::Graf
  )
else()
  message(WARNING "TrackHeed.hh not found in include path. three_wire_trackheed will not be built.")
endif()