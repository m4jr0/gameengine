# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

cmake_minimum_required(VERSION 3.21)

include("${CMAKE_CURRENT_LIST_DIR}/Prism.cmake")
prism_get_cpp_marker(marker)
string(APPEND marker "\n")

if(IS_SYMLINK "${OUTPUT}" OR IS_DIRECTORY "${OUTPUT}")
  message(FATAL_ERROR "invalid Prism wrapper output: ${OUTPUT}")
endif()

if(EXISTS "${OUTPUT}")
  string(LENGTH "${marker}" length)
  file(READ "${OUTPUT}" ownership LIMIT ${length})

  if(NOT ownership STREQUAL marker)
    message(FATAL_ERROR "refusing to overwrite non-generated output: ${OUTPUT}")
  endif()
endif()

# Replace the directory entry rather than modifying an existing linked file.
file(WRITE "${OUTPUT}.tmp" "${marker}#pragma once\n\n#include \"${HEADER_PATH}\"\n")
file(RENAME "${OUTPUT}.tmp" "${OUTPUT}")
