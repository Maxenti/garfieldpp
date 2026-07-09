#----------------------------------------------------------------
# Generated CMake target import file.
#----------------------------------------------------------------

# Commands may need to know the format version.
set(CMAKE_IMPORT_FILE_VERSION 1)

# Import target "Magboltz::Magboltz" for configuration ""
set_property(TARGET Magboltz::Magboltz APPEND PROPERTY IMPORTED_CONFIGURATIONS NOCONFIG)
set_target_properties(Magboltz::Magboltz PROPERTIES
  IMPORTED_LOCATION_NOCONFIG "${_IMPORT_PREFIX}/lib64/libMagboltz.so.11.19"
  IMPORTED_SONAME_NOCONFIG "libMagboltz.so.11"
  )

list(APPEND _cmake_import_check_targets Magboltz::Magboltz )
list(APPEND _cmake_import_check_files_for_Magboltz::Magboltz "${_IMPORT_PREFIX}/lib64/libMagboltz.so.11.19" )

# Commands beyond this point should not need to know the version.
set(CMAKE_IMPORT_FILE_VERSION)
