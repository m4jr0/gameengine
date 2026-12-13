# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

# Discover definitions within a single target's source root.
function(comet_generate_prism)
  cmake_parse_arguments(PARSE_ARGV 0 PRISM "PUBLIC_HEADERS" "TARGET;SOURCE_DIR" "")

  if(PRISM_UNPARSED_ARGUMENTS OR NOT PRISM_TARGET OR NOT PRISM_SOURCE_DIR)
    message(FATAL_ERROR "comet_generate_prism requires TARGET and SOURCE_DIR")
  endif()

  if(NOT TARGET "${PRISM_TARGET}")
    message(FATAL_ERROR "Prism generation requires an existing consumer target")
  endif()

  get_filename_component(source_dir "${PRISM_SOURCE_DIR}" ABSOLUTE)

  file(GLOB_RECURSE definitions CONFIGURE_DEPENDS "${source_dir}/*.prism")
  set(generated_root "${CMAKE_CURRENT_BINARY_DIR}/generated/prism/${PRISM_TARGET}")
  set(generated_dir "${generated_root}/config-$<CONFIG>")
  set(header_paths "")
  set(headers "")
  set(guards "")

  set(bindings "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../../comet/prism/cpp.bindings")
  set(native_root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../../comet/prism/types")
  file(GLOB_RECURSE native_definitions CONFIGURE_DEPENDS "${native_root}/*.prism")

  set(debug_source "")

  foreach(definition IN LISTS definitions)
    if(PRISM_PUBLIC_HEADERS)
      string(REGEX REPLACE "\\.prism$" ".h" public_header "${definition}")
      if(NOT EXISTS "${public_header}" OR IS_DIRECTORY "${public_header}")
        message(FATAL_ERROR "missing Prism public header: ${public_header}")
      endif()
    endif()

    file(RELATIVE_PATH relative "${source_dir}" "${definition}")

    string(REGEX REPLACE "\\.prism$" ".generated.h" header_path "${relative}")
    string(TOUPPER "${header_path}" guard)
    string(REGEX REPLACE "[^A-Z0-9]+" "_" guard "${guard}")
    string(REGEX REPLACE "^_+" "" guard "${guard}")

    if(guard IN_LIST guards)
      message(FATAL_ERROR "Prism include guard collision: ${header_path}")
    endif()

    list(APPEND guards "${guard}")
    set(header "${generated_dir}/${header_path}")
    get_filename_component(header_dir "${header}" DIRECTORY)

    # Reuse the generation arguments for manual debugging.
    set(prism_arguments --input "${definition}"
      --import-dir "${source_dir}" --import-dir "${native_root}"
      --generator cpp --bindings "${bindings}" --output "${header}"
      --header-path "${header_path}")

    if(PRISM_PUBLIC_HEADERS)
      list(APPEND prism_arguments --public-headers)
    endif()

    # Reuse the arguments in an IDE-launchable executable.
    string(APPEND debug_source "  {\n    const char* args[] = {\"prismc\",\n")

    foreach(argument IN LISTS prism_arguments)
      string(APPEND debug_source "      R\"prism(${argument})prism\",\n")
    endforeach()

    string(APPEND debug_source "    };\n    if (Run(args)) return 1;\n  }\n")

    add_custom_command(OUTPUT "${header}"
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${header_dir}"
      COMMAND $<TARGET_FILE:prismc> ${prism_arguments}
      DEPENDS prismc ${definitions} ${native_definitions} "${bindings}"
      VERBATIM)

    list(APPEND headers "${header}")
    list(APPEND header_paths "${header_path}")
  endforeach()

  # Remove only obsolete headers from Prism-owned configuration directories.
  file(GLOB_RECURSE existing_headers RELATIVE "${generated_root}"
    "${generated_root}/*.generated.h")

  foreach(existing IN LISTS existing_headers)
    if(NOT existing MATCHES "^config-[^/]*/")
      # Older layouts are obsolete within this dedicated directory.
      file(REMOVE "${generated_root}/${existing}")
      continue()
    endif()
    string(REGEX REPLACE "^config-[^/]*/" "" relative "${existing}")

    if(NOT relative IN_LIST header_paths)
      file(REMOVE "${generated_root}/${existing}")
    endif()
  endforeach()

  set_property(DIRECTORY APPEND PROPERTY ADDITIONAL_CLEAN_FILES
    "${generated_dir}")

  if(NOT definitions)
    return()
  endif()

  set(debug_target "${PRISM_TARGET}_prism_debug")
  set(debug_main "${CMAKE_CURRENT_BINARY_DIR}/${debug_target}-$<CONFIG>.cc")
  file(GENERATE OUTPUT "${debug_main}" CONTENT
    "#include \"cli/debug_driver.h\"\nint main() {\n${debug_source}  return 0;\n}\n")
  add_executable(${debug_target} EXCLUDE_FROM_ALL "${debug_main}")
  target_link_libraries(${debug_target} PRIVATE prism_cli_driver)

  add_custom_target(${PRISM_TARGET}_prism_generated DEPENDS ${headers})
  add_dependencies(${PRISM_TARGET} ${PRISM_TARGET}_prism_generated)

  target_sources(${PRISM_TARGET} PRIVATE ${definitions} ${headers})
  set_source_files_properties(${definitions} PROPERTIES HEADER_FILE_ONLY TRUE)
  target_include_directories(${PRISM_TARGET} PUBLIC
    "$<BUILD_INTERFACE:${generated_dir}>")
endfunction()
