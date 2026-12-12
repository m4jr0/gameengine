# Invoked by the root project's project() call; defer until targets exist.
cmake_language(DEFER CALL add_subdirectory
  "${CMAKE_SOURCE_DIR}/experiments/prism-rust/complex"
  "${CMAKE_BINARY_DIR}/complex-probe")
