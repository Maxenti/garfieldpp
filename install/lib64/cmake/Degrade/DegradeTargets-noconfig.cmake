#----------------------------------------------------------------
# Generated CMake target import file.
#----------------------------------------------------------------

# Commands may need to know the format version.
set(CMAKE_IMPORT_FILE_VERSION 1)

# Import target "Degrade::Degrade" for configuration ""
set_property(TARGET Degrade::Degrade APPEND PROPERTY IMPORTED_CONFIGURATIONS NOCONFIG)
set_target_properties(Degrade::Degrade PROPERTIES
  IMPORTED_LOCATION_NOCONFIG "${_IMPORT_PREFIX}/lib64/libDegrade.so.3.17"
  IMPORTED_SONAME_NOCONFIG "libDegrade.so.3"
  )

list(APPEND _cmake_import_check_targets Degrade::Degrade )
list(APPEND _cmake_import_check_files_for_Degrade::Degrade "${_IMPORT_PREFIX}/lib64/libDegrade.so.3.17" )

# Commands beyond this point should not need to know the version.
set(CMAKE_IMPORT_FILE_VERSION)
