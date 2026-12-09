# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

################################################################################
#
# Comet tools CMake file
#
################################################################################

# Subdirectories ###############################################################
add_subdirectory(assetc)

if(COMET_BUILD_PRISM)
  add_subdirectory(prism)
endif()
