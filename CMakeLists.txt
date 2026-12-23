#
# Open Surge Engine
# CMakeLists.txt - CMake script
# Copyright 2008-2026  Alexandre Martins <alemartf@gmail.com>
# http://opensurge2d.org
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.
#

# ------------------------------------------
# Initialization
# ------------------------------------------

cmake_minimum_required(VERSION 3.22)
# Explicitly normalize install destinations on CMake versions that support it.
if(POLICY CMP0177)
  cmake_policy(SET CMP0177 NEW)
endif()
project(opensurge LANGUAGES C CXX)

# Diagnostics must not embed developer workspace/home paths. Symbols stay in private builds.
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
 add_compile_options("-ffile-prefix-map=${CMAKE_SOURCE_DIR}=PowerSurge" "-ffile-prefix-map=${CMAKE_BINARY_DIR}=build")
 if(DEFINED ENV{USERPROFILE})
  file(TO_CMAKE_PATH "$ENV{USERPROFILE}" PS_BUILD_HOME)
  add_compile_options("-ffile-prefix-map=${PS_BUILD_HOME}=build-host")
 endif()
endif()


set(CMAKE_C_STANDARD 99)
set(GAME_UNIXNAME "opensurge")
set(GAME_NAME "PowerSurge")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/src/misc/cmake")
set(HELP "Tweak the options or get help at opensurge2d.org")
set(DEFS "") # our #defines

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE "RelWithDebInfo" CACHE STRING "Debug | Release | MinSizeRel | RelWithDebInfo" FORCE)
  set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "MinSizeRel" "RelWithDebInfo")
endif()

include(utils)
read_game_version(GAME_VERSION_STRING GAME_VERSION_MAJOR GAME_VERSION_MINOR GAME_VERSION_PATCH GAME_VERSION_BUILD)
read_powersurge_version("${CMAKE_CURRENT_SOURCE_DIR}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/core/powersurge_version.h" "${CMAKE_CURRENT_SOURCE_DIR}/src/misc/powersurge.ico")
read_game_years(GAME_YEARS)

message("${GAME_NAME} version ${POWERSURGE_VERSION_STRING} (engine compatibility ${GAME_VERSION_STRING})")




# ------------------------------------------
# User options
# ------------------------------------------

option(ALLEGRO_MONOLITH "Use the monolith version of Allegro" OFF)
option(SURGESCRIPT_STATIC "Link SurgeScript statically" OFF)

# Link Allegro statically
option(ALLEGRO_STATIC "Link Allegro statically (Windows only)" OFF)
if(ALLEGRO_STATIC)
  list(APPEND DEFS "ALLEGRO_STATICLINK=1")
endif()

# Run in place?
option(GAME_RUNINPLACE "Read assets only from the directory of the executable" OFF)
if(GAME_RUNINPLACE)
  list(APPEND DEFS "GAME_RUNINPLACE=1")
endif()

# Set the build type & version - this helps identify the platform and the development builds
set(GAME_BUILD_VERSION "" CACHE STRING "Build type & version (optional)")
if(NOT GAME_BUILD_VERSION STREQUAL "")
  list(APPEND DEFS "GAME_BUILD_VERSION=\"${GAME_BUILD_VERSION}\"")
endif()

# Set the build date
option(WANT_BUILD_DATE "Include the build date in the binary" ON)
if(WANT_BUILD_DATE)
  list(APPEND DEFS "GAME_BUILD_DATE=__DATE__")
endif()

# Play a MOD (options screen)
option(WANT_PLAYMOD "Display the MOD loader in the options screen" ON)
if(WANT_PLAYMOD)
  list(APPEND DEFS "WANT_PLAYMOD=1")
endif()

# OpenGL ES
option(WANT_GLES "Use OpenGL ES (Android and X11)" OFF)
if(WANT_GLES)
  list(APPEND DEFS "WANT_GLES=1")
endif()

# FastDraw
option(WANT_FASTDRAW "Use the FastDraw mini-library" ON)
if(WANT_FASTDRAW)
  list(APPEND DEFS "WANT_FASTDRAW=1")
endif()

# Improved Gamepad support
option(WANT_BETTER_GAMEPAD "Autodetect gamepad layouts for consistent cross-platform behavior" ON)
if(WANT_BETTER_GAMEPAD)
  list(APPEND DEFS "WANT_BETTER_GAMEPAD=1")
endif()

# Deterministic builds
option(WANT_DETERMINISTIC_BUILD "Enable deterministic builds. This option cannot affect any dependencies" OFF)
if(WANT_DETERMINISTIC_BUILD AND WANT_BUILD_DATE)
  message(WARNING "Deterministic builds: option WANT_BUILD_DATE is on")
endif()

# User-specified paths
set(ALLEGRO_LIBRARY_PATH "${CMAKE_LIBRARY_PATH}" CACHE PATH "Where to look for Allegro & its dependencies")
set(ALLEGRO_INCLUDE_PATH "${CMAKE_INCLUDE_PATH}" CACHE PATH "Where to look for the header files of Allegro")
set(SURGESCRIPT_LIBRARY_PATH "${CMAKE_LIBRARY_PATH}" CACHE PATH "Where to look for SurgeScript")
set(SURGESCRIPT_INCLUDE_PATH "${CMAKE_INCLUDE_PATH}" CACHE PATH "Where to look for the header files of SurgeScript")
set(PHYSFS_LIBRARY_PATH "${CMAKE_LIBRARY_PATH}" CACHE PATH "Where to look for PhysicsFS")
set(PHYSFS_INCLUDE_PATH "${CMAKE_INCLUDE_PATH}" CACHE PATH "Where to look for the header files of PhysicsFS")

set(GAME_DISTDIR "." CACHE PATH "Installation directory of the game, relative to the build folder, when running in place")

if(UNIX)
  set(GAME_BINDIR "games" CACHE PATH "Installation directory of the executable. It will be appended to CMAKE_INSTALL_PREFIX if it's a relative path")
  set(GAME_DATADIR "share/games/${GAME_UNIXNAME}" CACHE PATH "Installation directory of the game data. It will be appended to CMAKE_INSTALL_PREFIX if it's a relative path")
  set(GAME_USERDIRNAME "${GAME_UNIXNAME}" CACHE PATH "Name of the user-modifiable asset directory")
endif()

if(UNIX AND NOT ANDROID)
  set(DESKTOP_ENTRY_PATH "/usr/share/applications" CACHE PATH "Installation directory of the .desktop file")
  set(DESKTOP_ICON_PATH "/usr/share/icons/hicolor/256x256/apps" CACHE PATH "Installation directory of the icon file")
  set(DESKTOP_METAINFO_PATH "/usr/share/metainfo" CACHE PATH "Installation directory of the metainfo file. You shouldn't change this (check the AppStream specfication)")
endif()

# Data folder
if(UNIX)
  list(APPEND DEFS "GAME_USERDIRNAME=\"${GAME_USERDIRNAME}\"")
  if(IS_ABSOLUTE "${GAME_DATADIR}")
    list(APPEND DEFS "GAME_DATADIR=\"${GAME_DATADIR}\"")
  else()
    list(APPEND DEFS "GAME_DATADIR=\"${CMAKE_INSTALL_PREFIX}/${GAME_DATADIR}\"")
  endif()
endif()




# ------------------------------------------
# Templates
# ------------------------------------------

# Generate the content of the credits screen
csv_to_cstr(COPYRIGHT_DATA_CSV "src/misc/copyright_data.csv")
generate_from_template("credits.c")

# Generate desktop & metadata files
if(DEFINED DESKTOP_ENTRY_PATH)

  # Find absolute paths
  cmake_path(APPEND DESKTOP_ICON_FULLPATH "${DESKTOP_ICON_PATH}" "powersurge.png")
  if(IS_ABSOLUTE "${GAME_BINDIR}")
    cmake_path(APPEND DESKTOP_EXEC_FULLPATH "${GAME_BINDIR}" "${GAME_UNIXNAME}")
  else()
    cmake_path(APPEND DESKTOP_EXEC_FULLPATH "${CMAKE_INSTALL_PREFIX}" "${GAME_BINDIR}" "${GAME_UNIXNAME}")
  endif()

  generate_from_template("opensurge.desktop")
  generate_from_template("opensurge.appdata.xml")

endif()

# Generate the resource file
if(WIN32)
  generate_from_template("opensurge.rc")
endif()




# ------------------------------------------
# Find the dependencies
# ------------------------------------------

# BSL audio selection. Signed: Mech.
set(BSL_AUDIO_BACKEND "SOLOUD" CACHE STRING "SOLOUD or ALLEGRO (legacy)")
set_property(CACHE BSL_AUDIO_BACKEND PROPERTY STRINGS SOLOUD ALLEGRO)
if(NOT BSL_AUDIO_BACKEND MATCHES "^(SOLOUD|ALLEGRO)$")
 message(FATAL_ERROR "Unsupported BSL_AUDIO_BACKEND")
endif()

include(libs)

# Allegro
find_path(ALLEGRO_INCDIR NAMES "allegro5/allegro.h" PATHS ${ALLEGRO_INCLUDE_PATH})
if(NOT ALLEGRO_INCDIR)
  message(FATAL_ERROR "Can't find allegro.h! ${HELP}")
else()
  message(STATUS "Found allegro.h at ${ALLEGRO_INCDIR}/allegro5")
endif()

set(LALLEGRO_ALL "")
foreach(A5_LIB ${ALLEGRO_LIBS})
  string(TOUPPER "L${A5_LIB}" _A5_LIB)
  find_library(${_A5_LIB} NAMES "${A5_LIB}" PATHS ${ALLEGRO_LIBRARY_PATH})
  if(NOT ${_A5_LIB})
    message(FATAL_ERROR "Can't find lib${A5_LIB}. ${HELP}")
  else()
    message(STATUS "Found lib${A5_LIB} at ${${_A5_LIB}}...")
    list(APPEND LALLEGRO_ALL "${${_A5_LIB}}")
  endif()
endforeach()

# SurgeScript
find_path(SURGESCRIPT_INCDIR NAMES "surgescript.h" PATHS ${SURGESCRIPT_INCLUDE_PATH})
if(NOT SURGESCRIPT_INCDIR)
  message(FATAL_ERROR "Can't find surgescript.h! ${HELP}")
else()
  message(STATUS "Found surgescript.h at ${SURGESCRIPT_INCDIR}")
endif()

# A previous build may have cached an archive from a temporary directory.
if(LSURGESCRIPT AND NOT EXISTS "${LSURGESCRIPT}")
  message(STATUS "Cached SurgeScript library is unavailable; searching again.")
  unset(LSURGESCRIPT CACHE)
  unset(LSURGESCRIPT)
endif()
find_library(LSURGESCRIPT NAMES "${SURGESCRIPT_LIB}" PATHS ${SURGESCRIPT_LIBRARY_PATH})
if(NOT LSURGESCRIPT)
  message(FATAL_ERROR "Can't find lib${SURGESCRIPT_LIB}! ${HELP}")
else()
  message(STATUS "Found lib${SURGESCRIPT_LIB} at ${LSURGESCRIPT}...")
endif()

# PhysicsFS
find_path(PHYSFS_INCDIR NAMES "physfs.h" PATHS ${PHYSFS_INCLUDE_PATH})
if(NOT PHYSFS_INCDIR)
  message(FATAL_ERROR "Can't find physfs.h! ${HELP}")
else()
  message(STATUS "Found physfs.h at ${PHYSFS_INCDIR}")
endif()

find_library(LPHYSFS NAMES "physfs" PATHS ${PHYSFS_LIBRARY_PATH})
if(NOT LPHYSFS)
  message(FATAL_ERROR "Can't find libphysfs! ${HELP}")
else()
  message(STATUS "Found libphysfs at ${LPHYSFS}...")
endif()




# ------------------------------------------
# Create the executable
# ------------------------------------------

include(srcs)

# Executable
if(WIN32)

  # Windows executable
  if(NOT MSVC)

    find_library(LM m)
    add_executable(${GAME_UNIXNAME} WIN32 ${GAME_SRCS})
    target_link_libraries(${GAME_UNIXNAME} ${LM} ${LSURGESCRIPT} ${LPHYSFS} ${LALLEGRO_ALL})
    target_include_directories(${GAME_UNIXNAME} PUBLIC ${SURGESCRIPT_INCDIR} ${PHYSFS_INCDIR} ${ALLEGRO_INCDIR})
    set_target_properties(${GAME_UNIXNAME} PROPERTIES COMPILE_FLAGS "-Wall")

    if(MINGW)
      if(NOT CMAKE_RC_COMPILER)
        set(CMAKE_RC_COMPILER windres)
      endif()
      execute_process(COMMAND ${CMAKE_RC_COMPILER} -O coff -o "${CMAKE_CURRENT_BINARY_DIR}/opensurge.res" -i "${CMAKE_CURRENT_BINARY_DIR}/src/misc/opensurge.rc" -I "${CMAKE_CURRENT_SOURCE_DIR}/src/misc" RESULT_VARIABLE PS_RESOURCE_RESULT)
      if(NOT PS_RESOURCE_RESULT STREQUAL "0")
        message(FATAL_ERROR "PowerSurge Windows resource compilation failed: ${PS_RESOURCE_RESULT}")
      endif()
      set_target_properties(${GAME_UNIXNAME} PROPERTIES LINK_FLAGS "-static-libgcc -static-libstdc++ \"${CMAKE_CURRENT_BINARY_DIR}/opensurge.res\"")
    endif()

    if(ALLEGRO_STATIC)
      set_target_properties(${GAME_UNIXNAME} PROPERTIES LINKER_LANGUAGE CXX)
    endif()

  else()

    add_executable(${GAME_UNIXNAME} WIN32 ${GAME_SRCS} ${GAME_HEADERS})
    target_link_libraries(${GAME_UNIXNAME} ${LSURGESCRIPT} ${LPHYSFS} ${LALLEGRO_ALL})
    target_include_directories(${GAME_UNIXNAME} PUBLIC ${SURGESCRIPT_INCDIR} ${PHYSFS_INCDIR} ${ALLEGRO_INCDIR})
    set_target_properties(${GAME_UNIXNAME} PROPERTIES COMPILE_FLAGS "/D_CRT_SECURE_NO_DEPRECATE /D_CRT_SECURE_NO_WARNINGS ${CMAKE_C_FLAGS}")

  endif()

elseif(ANDROID)

  # Android: shared library
  find_library(LM m)
  find_library(LLOG log)
  add_library(${GAME_UNIXNAME} SHARED ${GAME_SRCS})
  target_link_libraries(${GAME_UNIXNAME} ${LM} ${LSURGESCRIPT} ${LPHYSFS} ${LALLEGRO_ALL} ${LLOG})
  target_include_directories(${GAME_UNIXNAME} PUBLIC ${SURGESCRIPT_INCDIR} ${PHYSFS_INCDIR} ${ALLEGRO_INCDIR})
  set_target_properties(${GAME_UNIXNAME} PROPERTIES COMPILE_FLAGS "-Wall")

elseif(UNIX)

  # Unix executable
  find_library(LM m)
  add_executable(${GAME_UNIXNAME} ${GAME_SRCS})
  target_link_libraries(${GAME_UNIXNAME} ${LM} ${LSURGESCRIPT} ${LPHYSFS} ${LALLEGRO_ALL})
  target_include_directories(${GAME_UNIXNAME} PUBLIC ${SURGESCRIPT_INCDIR} ${PHYSFS_INCDIR} ${ALLEGRO_INCDIR})
  set_target_properties(${GAME_UNIXNAME} PROPERTIES COMPILE_FLAGS "-Wall")

endif()

# Our #defines
target_compile_definitions(${GAME_UNIXNAME} PUBLIC ${DEFS})

# Target properties
set_target_properties(${GAME_UNIXNAME} PROPERTIES PROJECT_LABEL "${GAME_NAME}")
if(GAME_RUNINPLACE)
  set_target_properties(${GAME_UNIXNAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()

# Deterministic builds
if(WANT_DETERMINISTIC_BUILD)
  make_deterministic(${GAME_UNIXNAME})
endif()




# ------------------------------------------
# Install the game
# ------------------------------------------

# Project-owned installation layout. Upstream sample-game folders are not inputs.
file(WRITE "${CMAKE_BINARY_DIR}/powersurge-preview.ini" "[preview]\nstartup=frontend\n")
# Installed builds use the same resource/definition ownership as portable builds. Signed: President.
include("${CMAKE_SOURCE_DIR}/cmake/Content.cmake")
function(ps_install_content destination)
 set(PS_SOURCE "${CMAKE_SOURCE_DIR}")
 ps_content_catalog()
 foreach(name IN LISTS PS_CONTENT_FILES)
  ps_content_source("${name}" source)
  get_filename_component(parent "${name}" DIRECTORY)
  install(FILES "${source}" DESTINATION "${destination}/${parent}")
 endforeach()
endfunction()

if(GAME_RUNINPLACE)
 install(TARGETS "${GAME_UNIXNAME}" RUNTIME DESTINATION "${GAME_DISTDIR}")
 install(FILES LICENSE README.md CHANGELOG.md CONTRIBUTING.md "${CMAKE_BINARY_DIR}/powersurge-preview.ini" DESTINATION "${GAME_DISTDIR}")
 ps_install_content("${GAME_DISTDIR}")
 file(READ "${CMAKE_SOURCE_DIR}/assets/game/database/project.json" PS_INSTALL_INDEX)
 string(JSON PS_INSTALL_PROJECT_ID GET "${PS_INSTALL_INDEX}" project_id)
 if(NOT PS_INSTALL_PROJECT_ID MATCHES "^project:[a-zA-Z0-9._:-]+$")
  message(FATAL_ERROR "Game project identity is invalid")
 endif()
 file(WRITE "${CMAKE_BINARY_DIR}/powersurge.project.json" "{\n  \"format\": 2,\n  \"kind\": \"powersurge-project\",\n  \"id\": \"${PS_INSTALL_PROJECT_ID}\",\n  \"name\": \"Bundled Project\",\n  \"entry_level\": \"level:editor-base\"\n}\n")
 file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/project-local-state")
 install(FILES "${CMAKE_BINARY_DIR}/powersurge.project.json" DESTINATION "${GAME_DISTDIR}")
 install(DIRECTORY "${CMAKE_BINARY_DIR}/project-local-state/" DESTINATION "${GAME_DISTDIR}/.powersurge")
else()
 install(TARGETS "${GAME_UNIXNAME}" RUNTIME DESTINATION "${GAME_BINDIR}")
 install(FILES LICENSE README.md CHANGELOG.md CONTRIBUTING.md DESTINATION "${GAME_DATADIR}")
 ps_install_content("${GAME_DATADIR}")
 if(UNIX AND NOT ANDROID AND DEFINED DESKTOP_ENTRY_PATH)
  install(FILES "${CMAKE_BINARY_DIR}/src/misc/opensurge.desktop" DESTINATION "${DESKTOP_ENTRY_PATH}" RENAME "powersurge.desktop")
  install(FILES "${CMAKE_BINARY_DIR}/src/misc/opensurge.appdata.xml" DESTINATION "${DESKTOP_METAINFO_PATH}" RENAME "io.github.Kaizersensei.PowerSurge.metainfo.xml")
  install(FILES "${CMAKE_SOURCE_DIR}/src/misc/powersurge-icon.png" DESTINATION "${DESKTOP_ICON_PATH}" RENAME "powersurge.png")
 endif()
endif()

include(bsl/foundation/audio/surge.cmake)

include(bsl/foundation/presentation/presentation.cmake)

target_sources(${GAME_UNIXNAME} PRIVATE src/cell_terrain/terrain.cpp src/cell_terrain/material_images.cpp src/cell_terrain/native.cpp src/cell_terrain/native_c.c)

# Vector geometry foundation; authoring/runtime integration remains in progress. Signed: President.
target_sources(${GAME_UNIXNAME} PRIVATE src/vector_terrain/geometry.cpp src/vector_terrain/draft.cpp src/vector_terrain/authoring.cpp src/vector_terrain/storage.cpp src/vector_terrain/tools.cpp src/vector_terrain/collision.cpp src/vector_terrain/world.cpp src/vector_terrain/api.cpp src/vector_terrain/obstacle.cpp src/vector_terrain/scene.cpp src/vector_terrain/visual.cpp src/vector_terrain/check.cpp
 bsl/third_party/clipper2/src/clipper.engine.cpp bsl/third_party/clipper2/src/clipper.offset.cpp bsl/third_party/clipper2/src/clipper.triangulation.cpp)
target_include_directories(${GAME_UNIXNAME} PRIVATE bsl/third_party/clipper2/include)

# BSL unified editor shell; pinned MIT toolkit. Signed: President.
target_sources(${GAME_UNIXNAME} PRIVATE src/ui/widgets.cpp src/ui/icons.cpp src/editor_shell/shell.cpp
 bsl/third_party/imgui/imgui.cpp bsl/third_party/imgui/imgui_draw.cpp
 bsl/third_party/imgui/imgui_tables.cpp bsl/third_party/imgui/imgui_widgets.cpp
 bsl/third_party/imgui/backends/imgui_impl_allegro5.cpp)
target_include_directories(${GAME_UNIXNAME} PRIVATE bsl/third_party/imgui)

# Experimental shared Box2D object capability. Signed: Mech.
add_subdirectory(bsl/third_party/box2d)
target_link_libraries(${GAME_UNIXNAME} box2d::box2d)
target_sources(${GAME_UNIXNAME} PRIVATE src/physics_lab/world.cpp src/physics_lab/bor_hurtbox.c src/physics_lab/object_factory.cpp)

# Native laboratories; ordinary source ownership, no staging scripts. Signed: President.
target_include_directories(${GAME_UNIXNAME} PRIVATE bsl/third_party/json/include)
target_sources(${GAME_UNIXNAME} PRIVATE src/walls/patch_presets.cpp src/authoring/documents.cpp src/authoring/hub.cpp src/authoring/document_check.cpp src/authoring/project_ui.cpp src/authoring/render_check.cpp src/authoring/prefab_decoration_visuals.cpp)

target_sources(${GAME_UNIXNAME} PRIVATE src/environment/projection.cpp src/environment/check.cpp src/environment/sky_frame.cpp src/environment/world_grade.cpp src/environment/scene_props.cpp src/environment/canvas_effect.cpp src/environment/sky.cpp src/environment/sky_check.cpp src/environment/background_runtime.cpp src/environment/background_check.cpp src/environment/background_preflight.cpp)

target_sources(${GAME_UNIXNAME} PRIVATE src/labs/lab.cpp src/labs/ui_compat_check.cpp src/lighting/surface.cpp src/lighting/study.cpp src/lighting/check.cpp src/lighting/terrain.cpp)

# Portable testing package; build inputs stay in the repository. Signed: President.
get_filename_component(PS_COMPILER_BIN "${CMAKE_C_COMPILER}" DIRECTORY)
add_custom_target(powersurge_portable
 COMMAND "${CMAKE_COMMAND}" "-DPS_EXE=$<TARGET_FILE:${GAME_UNIXNAME}>"
 "-DPS_SOURCE=${CMAKE_SOURCE_DIR}" "-DPS_OUTPUT=${CMAKE_SOURCE_DIR}/build"
 "-DPS_DLLDIR=${PS_COMPILER_BIN}" "-DPS_OBJDUMP=${CMAKE_OBJDUMP}"
 -P "${CMAKE_SOURCE_DIR}/cmake/Portable.cmake"
 DEPENDS ${GAME_UNIXNAME} VERBATIM)

# Public promotion is explicit and hash-bound to a passing native scenario. Signed: President.
add_custom_target(powersurge_candidate
 COMMAND "${CMAKE_COMMAND}" "-DPS_EXE=$<TARGET_FILE:${GAME_UNIXNAME}>"
 "-DPS_SOURCE=${CMAKE_SOURCE_DIR}" "-DPS_OUTPUT=${CMAKE_BINARY_DIR}/../private/public-candidate-v10"
 "-DPS_DLLDIR=${PS_COMPILER_BIN}" "-DPS_OBJDUMP=${CMAKE_OBJDUMP}" "-DPS_STRIP=${CMAKE_STRIP}"
 -P "${CMAKE_SOURCE_DIR}/cmake/Portable.cmake"
 DEPENDS ${GAME_UNIXNAME} VERBATIM)
add_custom_target(powersurge_public
 COMMAND "${CMAKE_COMMAND}" "-DPS_SOURCE=${CMAKE_SOURCE_DIR}"
 "-DPS_INPUT=${CMAKE_BINARY_DIR}/../private/public-candidate-v10" "-DPS_PUBLIC_ROOT=${CMAKE_BINARY_DIR}/../public"
 -P "${CMAKE_SOURCE_DIR}/cmake/Public.cmake"
 DEPENDS powersurge_candidate VERBATIM)

# Parametric rectangle walls: renderer, native terrain provider and shared level documents. Signed: President.
target_sources(${GAME_UNIXNAME} PRIVATE src/walls/runtime.cpp)
