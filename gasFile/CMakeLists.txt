cmake_minimum_required(VERSION 3.12 FATAL_ERROR)
project(GasFile)

# Find Garfield
if(NOT TARGET Garfield::Garfield)
  find_package(Garfield REQUIRED)
endif()

# Find ROOT
find_package(ROOT REQUIRED COMPONENTS Spectrum)


#---Define executables----------------------------------------------------------
add_executable(gasfile_mm_iso gasfile_mm_iso.C)
# Link everything: Garfield + ROOT + Spectrum
target_link_libraries(gasfile_mm_iso
  Garfield::Garfield
  ROOT::Spectrum
)

add_executable(gasfile_he_iso gasfile_he_iso.C)
# Link everything: Garfield + ROOT + Spectrum
target_link_libraries(gasfile_he_iso
  Garfield::Garfield
  ROOT::Spectrum
)