cmake_minimum_required(VERSION 3.12 FATAL_ERROR)
project(drift_chamber)

# Find Garfield
if(NOT TARGET Garfield::Garfield)
  find_package(Garfield REQUIRED)
endif()

# Find ROOT
find_package(ROOT REQUIRED COMPONENTS Spectrum)

# Executable
add_executable(drift_chamber drift_chamber.cpp)

# Link everything: Garfield + ROOT + Spectrum
target_link_libraries(drift_chamber
  Garfield::Garfield
  ROOT::Spectrum
)