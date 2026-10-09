# SPDX-FileCopyrightText: <text>Copyright 2026 Arm Limited and/or its affiliates
# <open-source-office@arm.com></text>
#
# SPDX-License-Identifier: MIT OR Apache-2.0 WITH LLVM-exception

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR
   NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64|ARM64)$")
  message(FATAL_ERROR "OPENRNG_USE_AOR requires Linux/AArch64")
endif()

set(OPENRNG_AOR_ROOT "" CACHE PATH "Existing AOR installation prefix")
if(OPENRNG_AOR_ROOT)
  # Recheck the selected prefix on every configure, including its interfaces.
  unset(OPENRNG_AOR_INCLUDE_DIR CACHE)
  unset(OPENRNG_AOR_LIBRARY CACHE)
  find_path(OPENRNG_AOR_INCLUDE_DIR mathlib.h
    PATHS "${OPENRNG_AOR_ROOT}/include" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
  find_library(OPENRNG_AOR_LIBRARY NAMES libmathlib.a
    PATHS "${OPENRNG_AOR_ROOT}/lib" "${OPENRNG_AOR_ROOT}/lib64"
    NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
  mark_as_advanced(OPENRNG_AOR_INCLUDE_DIR OPENRNG_AOR_LIBRARY)
  if(NOT OPENRNG_AOR_INCLUDE_DIR OR NOT OPENRNG_AOR_LIBRARY)
    message(FATAL_ERROR
      "OPENRNG_AOR_ROOT must contain include/mathlib.h and lib/libmathlib.a (or lib64/libmathlib.a)")
  endif()

  function(openrng_check_aor)
    set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
    # libm's vector routines could mask missing AOR symbols.
    unset(OPENRNG_AOR_INTERFACE_WORKS CACHE)
    try_compile(OPENRNG_AOR_INTERFACE_WORKS
      "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/CheckAOR"
      "${CMAKE_CURRENT_LIST_DIR}/aor.c"
      CMAKE_FLAGS "-DINCLUDE_DIRECTORIES:STRING=${OPENRNG_AOR_INCLUDE_DIR}"
      COMPILE_DEFINITIONS -march=armv8-a+sve
      LINK_LIBRARIES "${OPENRNG_AOR_LIBRARY}"
      OUTPUT_VARIABLE aor_probe_output)
    if(NOT OPENRNG_AOR_INTERFACE_WORKS)
      message(FATAL_ERROR
        "AOR at OPENRNG_AOR_ROOT lacks the required math interfaces or cannot be linked:\n${aor_probe_output}")
    endif()
  endfunction()
  openrng_check_aor()

  add_library(openrng_aor STATIC IMPORTED GLOBAL)
  set_target_properties(openrng_aor PROPERTIES
    IMPORTED_LOCATION "${OPENRNG_AOR_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${OPENRNG_AOR_INCLUDE_DIR}")
  message(STATUS "OpenRNG math: Arm Optimized Routines at ${OPENRNG_AOR_ROOT}")
  return()
endif()

include(ExternalProject)
include(GNUInstallDirs)
find_program(OPENRNG_AOR_MAKE NAMES gmake make)
if(NOT OPENRNG_AOR_MAKE)
  message(FATAL_ERROR "OPENRNG_USE_AOR requires GNU make")
endif()

set(OPENRNG_AOR_REVISION 5288c42dd2bb61ffcadd6945a1a4655f993889b2
    CACHE STRING "Arm Optimized Routines revision")
set(OPENRNG_AOR_SOURCE_DIR "" CACHE PATH "Existing AOR source directory (offline builds)")
set(OPENRNG_AOR_GIT_URL "https://github.com/ARM-software/optimized-routines.git"
    CACHE STRING "Repository for the pinned Arm Optimized Routines dependency")

if(OPENRNG_AOR_SOURCE_DIR)
  # Let make check for local source edits on every build.
  set(aor_download SOURCE_DIR "${OPENRNG_AOR_SOURCE_DIR}"
                   DOWNLOAD_COMMAND "" UPDATE_COMMAND "" BUILD_ALWAYS TRUE)
else()
  set(aor_download GIT_REPOSITORY "${OPENRNG_AOR_GIT_URL}"
                   GIT_TAG "${OPENRNG_AOR_REVISION}")
endif()

# Each OpenRNG build has its own AOR objects and compiler/flag configuration.
# Explicit PIC is needed even for the archive: shared OpenRNG links it too.
string(TOUPPER "${CMAKE_BUILD_TYPE}" aor_build_type)
set(aor_cflags "-std=c99 -O3 -g -fPIC ${CMAKE_C_FLAGS} ${CMAKE_C_FLAGS_${aor_build_type}}")
set(aor_cc "${CMAKE_C_COMPILER}")
if(CMAKE_C_COMPILER_ARG1)
  string(APPEND aor_cc " ${CMAKE_C_COMPILER_ARG1}")
endif()
if(CMAKE_C_COMPILER_TARGET)
  string(APPEND aor_cflags " --target=${CMAKE_C_COMPILER_TARGET}")
endif()
if(CMAKE_SYSROOT)
  string(APPEND aor_cflags " --sysroot=${CMAKE_SYSROOT}")
endif()

set(aor_prefix "${CMAKE_CURRENT_BINARY_DIR}/aor")
set(aor_install "${aor_prefix}/install")

# GNU make does not track command-line flag changes. Give each recipe its own
# object directory so reconfiguring flags cannot silently reuse stale objects.
string(SHA256 aor_key "${OPENRNG_AOR_REVISION};${aor_cc};${CMAKE_C_COMPILER_VERSION};${aor_cflags};${CMAKE_AR};${CMAKE_RANLIB};${OPENRNG_AOR_SOURCE_DIR};${OPENRNG_AOR_GIT_URL}")

ExternalProject_Add(openrng_aor_build
  PREFIX "${aor_prefix}"
  BINARY_DIR "${aor_prefix}/build-${aor_key}"
  ${aor_download}
  CONFIGURE_COMMAND ""
  BUILD_COMMAND "${OPENRNG_AOR_MAKE}" -f <SOURCE_DIR>/config.mk.dist
    -f <SOURCE_DIR>/Makefile srcdir=<SOURCE_DIR> SUBS=math ARCH=aarch64 OS=Linux
    "CC=${aor_cc}" "AR=${CMAKE_AR}" "RANLIB=${CMAKE_RANLIB}"
    "CFLAGS=${aor_cflags}" -j4 build/lib/libmathlib.a
  COMMAND ${CMAKE_COMMAND} -E make_directory <INSTALL_DIR>/include <INSTALL_DIR>/lib
  COMMAND ${CMAKE_COMMAND} -E copy_if_different <SOURCE_DIR>/math/include/mathlib.h <INSTALL_DIR>/include/mathlib.h
  COMMAND ${CMAKE_COMMAND} -E copy_if_different <BINARY_DIR>/build/lib/libmathlib.a <INSTALL_DIR>/lib/libmathlib.a
  COMMAND ${CMAKE_COMMAND} -E copy_if_different <SOURCE_DIR>/LICENSE <INSTALL_DIR>/LICENSE
  INSTALL_COMMAND ""
  INSTALL_DIR "${aor_install}"
  # Stage the archive in the build step, which owns this byproduct.
  BUILD_BYPRODUCTS "${aor_install}/lib/libmathlib.a"
  LOG_DOWNLOAD ON LOG_BUILD ON LOG_INSTALL ON)

file(MAKE_DIRECTORY "${aor_install}/include")
add_library(openrng_aor STATIC IMPORTED GLOBAL)
set_target_properties(openrng_aor PROPERTIES
  IMPORTED_LOCATION "${aor_install}/lib/libmathlib.a"
  INTERFACE_INCLUDE_DIRECTORIES "${aor_install}/include")
add_dependencies(openrng_aor openrng_aor_build)
install(FILES "${aor_install}/include/mathlib.h" DESTINATION include)
install(FILES "${aor_install}/lib/libmathlib.a" DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES "${aor_install}/LICENSE" DESTINATION ${CMAKE_INSTALL_DATADIR}/openrng/licenses/aor)
message(STATUS "OpenRNG math: Arm Optimized Routines ${OPENRNG_AOR_REVISION}")
