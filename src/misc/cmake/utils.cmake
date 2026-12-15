# Read the independent PowerSurge application version without changing engine compatibility.
function(read_powersurge_version ROOT)
  set(VERSION_FILE "${ROOT}/src/core/powersurge_version.h")
  foreach(PART MAJOR MINOR PATCH SERIAL PRERELEASE)
    file(STRINGS "${VERSION_FILE}" LINE REGEX "^#define[ \t]+POWERSURGE_VERSION_${PART}[ \t]+[0-9]+$")
    if(NOT LINE)
      message(FATAL_ERROR "Missing PowerSurge version ${PART}")
    endif()
    string(REGEX REPLACE "^#define[ \t]+POWERSURGE_VERSION_${PART}[ \t]+([0-9]+)$" "\\1" VALUE "${LINE}")
    if(VALUE GREATER 65535)
      message(FATAL_ERROR "PowerSurge version ${PART} exceeds the Windows resource limit")
    endif()
    set(POWERSURGE_VERSION_${PART} "${VALUE}")
    set(POWERSURGE_VERSION_${PART} "${VALUE}" PARENT_SCOPE)
  endforeach()
  file(STRINGS "${VERSION_FILE}" LINE REGEX "^#define[ \t]+POWERSURGE_VERSION_STAGE[ \t]+\"[abc]\"$")
  if(NOT LINE)
    message(FATAL_ERROR "Invalid PowerSurge release stage")
  endif()
  string(REGEX REPLACE "^#define[ \t]+POWERSURGE_VERSION_STAGE[ \t]+\"([abc])\"$" "\\1" STAGE "${LINE}")
  set(DISPLAY "${POWERSURGE_VERSION_MAJOR}.${POWERSURGE_VERSION_MINOR}.${POWERSURGE_VERSION_PATCH}")
  if(POWERSURGE_VERSION_PRERELEASE STREQUAL "1")
    if(POWERSURGE_VERSION_SERIAL LESS 1)
      message(FATAL_ERROR "A PowerSurge prerelease requires a positive serial")
    endif()
    string(APPEND DISPLAY "-${STAGE}${POWERSURGE_VERSION_SERIAL}")
  elseif(NOT POWERSURGE_VERSION_PRERELEASE STREQUAL "0" OR NOT POWERSURGE_VERSION_SERIAL STREQUAL "0")
    message(FATAL_ERROR "An official PowerSurge release requires PRERELEASE 0 and SERIAL 0")
  endif()
  set(POWERSURGE_VERSION_STRING "${DISPLAY}" PARENT_SCOPE)
endfunction()

# Read game version
function(read_game_version OUT_GAME_VERSION_STRING OUT_GAME_VERSION_MAJOR OUT_GAME_VERSION_MINOR OUT_GAME_VERSION_PATCH OUT_GAME_VERSION_BUILD)
  set(VERSION_FILE "${CMAKE_CURRENT_SOURCE_DIR}/src/core/global.h")
  set(VERSION_MAJOR_REGEX "#define[ \t]+GAME_VERSION_SUP[ \t]+(.+)")
  set(VERSION_MINOR_REGEX "#define[ \t]+GAME_VERSION_SUB[ \t]+(.+)")
  set(VERSION_PATCH_REGEX "#define[ \t]+GAME_VERSION_WIP[ \t]+(.+)")
  set(VERSION_BUILD_REGEX "#define[ \t]+GAME_VERSION_FIX[ \t]+(.+)")
  file(STRINGS "${VERSION_FILE}" GAME_VERSION_MAJOR REGEX "${VERSION_MAJOR_REGEX}")
  file(STRINGS "${VERSION_FILE}" GAME_VERSION_MINOR REGEX "${VERSION_MINOR_REGEX}")
  file(STRINGS "${VERSION_FILE}" GAME_VERSION_PATCH REGEX "${VERSION_PATCH_REGEX}")
  file(STRINGS "${VERSION_FILE}" GAME_VERSION_BUILD REGEX "${VERSION_BUILD_REGEX}")
  string(REGEX REPLACE ${VERSION_MAJOR_REGEX} "\\1" GAME_VERSION_MAJOR "${GAME_VERSION_MAJOR}")
  string(REGEX REPLACE ${VERSION_MINOR_REGEX} "\\1" GAME_VERSION_MINOR "${GAME_VERSION_MINOR}")
  string(REGEX REPLACE ${VERSION_PATCH_REGEX} "\\1" GAME_VERSION_PATCH "${GAME_VERSION_PATCH}")
  string(REGEX REPLACE ${VERSION_BUILD_REGEX} "\\1" GAME_VERSION_BUILD "${GAME_VERSION_BUILD}")
  set(${OUT_GAME_VERSION_STRING} "${GAME_VERSION_MAJOR}.${GAME_VERSION_MINOR}.${GAME_VERSION_PATCH}.${GAME_VERSION_BUILD}" PARENT_SCOPE)
  set(${OUT_GAME_VERSION_MAJOR} "${GAME_VERSION_MAJOR}" PARENT_SCOPE)
  set(${OUT_GAME_VERSION_MINOR} "${GAME_VERSION_MINOR}" PARENT_SCOPE)
  set(${OUT_GAME_VERSION_PATCH} "${GAME_VERSION_PATCH}" PARENT_SCOPE)
  set(${OUT_GAME_VERSION_BUILD} "${GAME_VERSION_BUILD}" PARENT_SCOPE)
endfunction()

# Read game years
function(read_game_years OUT_GAME_YEARS)
  set(YEARS_FILE "${CMAKE_CURRENT_SOURCE_DIR}/src/core/global.h")
  set(YEARS_REGEX "#define[ \t]+GAME_YEAR[S]?[ \t]+\"(.+)\"")
  file(STRINGS "${YEARS_FILE}" GAME_YEARS REGEX "${YEARS_REGEX}")
  string(REGEX REPLACE ${YEARS_REGEX} "\\1" GAME_YEARS "${GAME_YEARS}")
  set(${OUT_GAME_YEARS} "${GAME_YEARS}" PARENT_SCOPE)
endfunction()

# Convert a .csv file to a C string
function(csv_to_cstr OUT_CSTR PATH_TO_CSV)
  set(CSTR "")
  file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/${PATH_TO_CSV}" CSV_FILE ENCODING UTF-8)
  foreach(LINE IN LISTS CSV_FILE)
    set(CSTR "${CSTR}\n\"${LINE}\\n\"")
  endforeach()
  set(${OUT_CSTR} "${CSTR}" PARENT_SCOPE)
endfunction()

# Generate a file from a template
function(generate_from_template TEMPLATE)
  configure_file("${CMAKE_CURRENT_SOURCE_DIR}/src/misc/${TEMPLATE}.in" "src/misc/${TEMPLATE}" @ONLY)
endfunction()

# Make a build deterministic
function(make_deterministic TARGET)
  if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" OR CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    # Use relative paths in __FILE__
    target_compile_options(${TARGET} PUBLIC "-ffile-prefix-map=${CMAKE_SOURCE_DIR}=.")
    target_compile_options(${TARGET} PUBLIC "-ffile-prefix-map=${CMAKE_BINARY_DIR}=.") # useful for auto-generated sources

    # Pick a random seed
    target_compile_options(${TARGET} PUBLIC "-frandom-seed=${CMAKE_PROJECT_NAME}")

    # Remove the build-id
    target_link_options(${TARGET} PUBLIC "-Wl,--build-id=none")
  else()
    message(FATAL_ERROR "Deterministic builds: unsupported compiler")
  endif()

  # Check if SOURCE_DATE_EPOCH is set
  if(NOT DEFINED ENV{SOURCE_DATE_EPOCH})
    message(FATAL_ERROR "Deterministic builds: environment variable SOURCE_DATE_EPOCH is not set!")
  endif()
endfunction()