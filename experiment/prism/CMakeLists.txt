# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

add_executable(prism_playground main.cc)
target_link_libraries(prism_playground PRIVATE prism_compiler)
