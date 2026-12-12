# Invoked by project(); create the target after Comet's targets exist.
function(prism_add_complex_probe)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  set(src "${CMAKE_SOURCE_DIR}/experiments/prism-rust/complex")
  set(out "${CMAKE_BINARY_DIR}/complex-probe/generated")
  add_custom_command(OUTPUT "${out}/complex.generated.h" "${out}/bindings.rs"
    COMMAND "${Python3_EXECUTABLE}" "${src}/generate.py"
      $<TARGET_FILE:prismc> "${out}"
    DEPENDS prismc "${src}/generate.py" "${src}/complex.prism"
      "${src}/bindings.json" VERBATIM)
  add_library(prism_complex_probe SHARED "${src}/bridge.cc"
    "${out}/complex.generated.h")
  target_include_directories(prism_complex_probe PRIVATE "${out}"
    "${CMAKE_SOURCE_DIR}/src/comet/runtime/include")
  target_link_libraries(prism_complex_probe PRIVATE comet_core)
  comet_configure_target(prism_complex_probe)
  set_target_properties(prism_complex_probe PROPERTIES OUTPUT_NAME complex_probe)
  target_link_options(prism_complex_probe PRIVATE "-Wl,--no-undefined")
endfunction()
cmake_language(DEFER CALL prism_add_complex_probe)
