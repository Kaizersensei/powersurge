if(POLICY CMP0207)
 cmake_policy(SET CMP0207 NEW)
endif()
# Test-ready Windows assembly; no Python or source restaging. Signed: President.
if(NOT WIN32)
 message(FATAL_ERROR "This first portable target is Windows-only")
endif()
if(NOT EXISTS "${PS_EXE}")
 message(FATAL_ERROR "Build the engine first")
endif()
include("${PS_SOURCE}/cmake/CheckContent.cmake")
ps_content_preflight("${PS_OUTPUT}")
file(MAKE_DIRECTORY "${PS_OUTPUT}")
# Keep an already-tested stripped candidate byte-identical across packaging calls.
# GNU PE stripping can refresh header bytes; do not regenerate it for an unchanged input.
set(candidate_current false)
if(DEFINED PS_STRIP)
 file(SHA256 "${PS_EXE}" source_digest)
 if(EXISTS "${PS_OUTPUT}/.strip-state" AND EXISTS "${PS_OUTPUT}/powersurge.exe")
  file(SHA256 "${PS_OUTPUT}/powersurge.exe" candidate_digest)
  file(READ "${PS_OUTPUT}/.strip-state" previous_strip)
  if(previous_strip STREQUAL "${source_digest}:${candidate_digest}")
   set(candidate_current true)
  endif()
 endif()
endif()
if(NOT candidate_current)
 file(COPY_FILE "${PS_EXE}" "${PS_OUTPUT}/powersurge.exe" ONLY_IF_DIFFERENT)
 if(DEFINED PS_STRIP)
  execute_process(COMMAND "${PS_STRIP}" --strip-debug --strip-unneeded "${PS_OUTPUT}/powersurge.exe" RESULT_VARIABLE stripped)
  if(NOT stripped EQUAL 0)
   message(FATAL_ERROR "Cannot prepare public candidate without debug symbols")
  endif()
  file(SHA256 "${PS_OUTPUT}/powersurge.exe" candidate_digest)
  file(WRITE "${PS_OUTPUT}/.strip-state" "${source_digest}:${candidate_digest}")
 endif()
endif()
# Engine and demonstration assets must match. Upstream startup content is not this preview.
ps_copy_content("${PS_OUTPUT}")
# The installed authoring project owns the shipped content directly. Signed: President.
set(bundled_root "${PS_OUTPUT}")
set(bundled_manifest "${bundled_root}/powersurge.project.json")
ps_content_plain("${bundled_manifest}")
ps_content_plain("${bundled_root}/.powersurge")
file(READ "${bundled_root}/database/project.json" bundled_index)
string(JSON bundled_id GET "${bundled_index}" project_id)
if(NOT bundled_id MATCHES "^project:[a-zA-Z0-9._:-]+$")
 message(FATAL_ERROR "Bundled project identity is invalid")
endif()
file(MAKE_DIRECTORY "${bundled_root}/.powersurge")
if(NOT EXISTS "${bundled_manifest}")
 file(WRITE "${bundled_manifest}" "{\n  \"format\": 2,\n  \"kind\": \"powersurge-project\",\n  \"id\": \"${bundled_id}\",\n  \"name\": \"Bundled Project\",\n  \"entry_level\": \"level:editor-base\"\n}\n")
endif()
file(COPY "${PS_SOURCE}/LICENSE" DESTINATION "${PS_OUTPUT}")
# Graphite. Preserve launch settings across portable updates.
ps_content_plain("${PS_OUTPUT}/powersurge.ini")
if(NOT EXISTS "${PS_OUTPUT}/powersurge.ini")
 file(WRITE "${PS_OUTPUT}/powersurge.ini" [=[# PowerSurge portable settings. Save and restart to apply.
# terrain_renderer = legacy, mesh or direct
# collision = cached or bitmap
[performance]
terrain_renderer=mesh
collision=cached
]=])
endif()
file(WRITE "${PS_OUTPUT}/powersurge-preview.ini" "[preview]\nstartup=frontend\n")
set(CMAKE_GET_RUNTIME_DEPENDENCIES_PLATFORM "windows+pe")
set(CMAKE_GET_RUNTIME_DEPENDENCIES_TOOL "objdump")
set(CMAKE_GET_RUNTIME_DEPENDENCIES_COMMAND "${PS_OBJDUMP}")
file(GET_RUNTIME_DEPENDENCIES EXECUTABLES "${PS_EXE}"
 DIRECTORIES "${PS_DLLDIR}"
 PRE_EXCLUDE_REGEXES "api-ms-.*" "ext-ms-.*"
 RESOLVED_DEPENDENCIES_VAR deps UNRESOLVED_DEPENDENCIES_VAR missing)
if(missing)
 message(FATAL_ERROR "Unresolved runtime dependencies: ${missing}")
endif()
foreach(dep IN LISTS deps)
 file(TO_CMAKE_PATH "${dep}" normalized)
 string(TOLOWER "${normalized}" lower)
 if(NOT lower MATCHES "/windows/")
  file(COPY "${dep}" DESTINATION "${PS_OUTPUT}")
 endif()
endforeach()
file(COPY_FILE "${PS_SOURCE}/licenses/runtime-dependency-packages.json" "${PS_OUTPUT}/dependency-packages.json" ONLY_IF_DIFFERENT)
include("${PS_SOURCE}/src/misc/cmake/utils.cmake")
read_powersurge_version("${PS_SOURCE}")
file(SHA256 "${PS_OUTPUT}/powersurge.exe" digest)
set(info [=[{
  "engine":"PowerSurge",
  "version":"@POWERSURGE_VERSION_STRING@",
  "status":"development-test-build",
  "binary_sha256":"@digest@",
  "signed":"President"
}
]=])
string(CONFIGURE "${info}" info @ONLY)
file(WRITE "${PS_OUTPUT}/build-info.json" "${info}")
message(STATUS "Portable test build: ${PS_OUTPUT}")
