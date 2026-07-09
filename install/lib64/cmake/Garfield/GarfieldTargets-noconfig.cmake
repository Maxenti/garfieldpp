#----------------------------------------------------------------
# Generated CMake target import file.
#----------------------------------------------------------------

# Commands may need to know the format version.
set(CMAKE_IMPORT_FILE_VERSION 1)

# Import target "Garfield::Heed" for configuration ""
set_property(TARGET Garfield::Heed APPEND PROPERTY IMPORTED_CONFIGURATIONS NOCONFIG)
set_target_properties(Garfield::Heed PROPERTIES
  IMPORTED_LINK_DEPENDENT_LIBRARIES_NOCONFIG "Garfield::GarfieldRandom"
  IMPORTED_LOCATION_NOCONFIG "${_IMPORT_PREFIX}/lib64/libHeed.so"
  IMPORTED_SONAME_NOCONFIG "libHeed.so"
  )

list(APPEND _cmake_import_check_targets Garfield::Heed )
list(APPEND _cmake_import_check_files_for_Garfield::Heed "${_IMPORT_PREFIX}/lib64/libHeed.so" )

# Import target "Garfield::Garfield" for configuration ""
set_property(TARGET Garfield::Garfield APPEND PROPERTY IMPORTED_CONFIGURATIONS NOCONFIG)
set_target_properties(Garfield::Garfield PROPERTIES
  IMPORTED_LOCATION_NOCONFIG "${_IMPORT_PREFIX}/lib64/libGarfield.so.0.3"
  IMPORTED_SONAME_NOCONFIG "libGarfield.so.0.3"
  )

list(APPEND _cmake_import_check_targets Garfield::Garfield )
list(APPEND _cmake_import_check_files_for_Garfield::Garfield "${_IMPORT_PREFIX}/lib64/libGarfield.so.0.3" )

# Import target "Garfield::GarfieldRandom" for configuration ""
set_property(TARGET Garfield::GarfieldRandom APPEND PROPERTY IMPORTED_CONFIGURATIONS NOCONFIG)
set_target_properties(Garfield::GarfieldRandom PROPERTIES
  IMPORTED_LINK_DEPENDENT_LIBRARIES_NOCONFIG "ROOT::MathCore"
  IMPORTED_LOCATION_NOCONFIG "${_IMPORT_PREFIX}/lib64/libGarfieldRandom.so"
  IMPORTED_SONAME_NOCONFIG "libGarfieldRandom.so"
  )

list(APPEND _cmake_import_check_targets Garfield::GarfieldRandom )
list(APPEND _cmake_import_check_files_for_Garfield::GarfieldRandom "${_IMPORT_PREFIX}/lib64/libGarfieldRandom.so" )

# Commands beyond this point should not need to know the version.
set(CMAKE_IMPORT_FILE_VERSION)
