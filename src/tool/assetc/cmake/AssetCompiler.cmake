# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

# Game tools inherit Comet's public headers, definitions and C++ standard
# through the static library, even when called from a parent project.
function(comet_add_asset_compiler)
  cmake_parse_arguments(PARSE_ARGV 0 TOOL "" "TARGET;PRISM_DIR;SCHEMA_DIR"
    "SOURCES;BINDINGS;IMPORT_DIRS;SCHEMA_IMPORTS")

  if(TOOL_UNPARSED_ARGUMENTS OR TOOL_KEYWORDS_MISSING_VALUES OR
      NOT TOOL_TARGET OR NOT TOOL_SOURCES)
    message(FATAL_ERROR "comet_add_asset_compiler requires TARGET and SOURCES")
  endif()

  add_executable(${TOOL_TARGET} ${TOOL_SOURCES})
  target_link_libraries(${TOOL_TARGET} PRIVATE Comet::AssetCompiler)

  if(TOOL_PRISM_DIR)
    comet_generate_prism(TARGET ${TOOL_TARGET} PUBLIC_HEADERS
      SOURCE_DIR "${TOOL_PRISM_DIR}"
      BINDINGS ${TOOL_BINDINGS}
      IMPORT_DIRS ${TOOL_IMPORT_DIRS}
      SCHEMA_DIR ${TOOL_SCHEMA_DIR}
      SCHEMA_IMPORTS ${TOOL_SCHEMA_IMPORTS})
  elseif(TOOL_BINDINGS OR TOOL_IMPORT_DIRS OR TOOL_SCHEMA_DIR OR TOOL_SCHEMA_IMPORTS)
    message(FATAL_ERROR "Prism options require PRISM_DIR")
  endif()
endfunction()
