cmake_minimum_required(VERSION 3.12 FATAL_ERROR)
project(plotgasfile)

# Find Garfield
if(NOT TARGET Garfield::Garfield)
  find_package(Garfield REQUIRED)
endif()

# Find ROOT
find_package(ROOT REQUIRED COMPONENTS Spectrum)


#---Define executables----------------------------------------------------------
add_executable(plotgasfile plotgasfile.C)
# Link everything: Garfield + ROOT + Spectrum
target_link_libraries(plotgasfile
  Garfield::Garfield
  ROOT::Spectrum
)

