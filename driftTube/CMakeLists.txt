cmake_minimum_required(VERSION 3.12 FATAL_ERROR)
project(timing)

# Find Garfield
if(NOT TARGET Garfield::Garfield)
  find_package(Garfield REQUIRED)
endif()

# Find ROOT
find_package(ROOT REQUIRED COMPONENTS Spectrum)

# Executable
# Link everything: Garfield + ROOT + Spectrum

add_executable(driftTube driftTube.C)
target_link_libraries(driftTube
  Garfield::Garfield
  ROOT::Spectrum
)

add_executable(driftTubeMC driftTubeMC.C)
target_link_libraries(driftTubeMC
  Garfield::Garfield
  ROOT::Spectrum
)