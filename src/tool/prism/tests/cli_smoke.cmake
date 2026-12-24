# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

cmake_minimum_required(VERSION 3.21)

file(REMOVE_RECURSE "${TEST_ROOT}")
file(MAKE_DIRECTORY "${TEST_ROOT}")

include("${CMAKE_CURRENT_LIST_DIR}/smoke/helpers.cmake")

foreach(suite IN ITEMS basic imports paths parallel native generics ownership batch schema)
  include("${CMAKE_CURRENT_LIST_DIR}/smoke/${suite}.cmake")
endforeach()

file(REMOVE_RECURSE "${TEST_ROOT}")
