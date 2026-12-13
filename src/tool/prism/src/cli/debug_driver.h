// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_CLI_DEBUG_DRIVER_H_
#define PRISM_CLI_DEBUG_DRIVER_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "cli/driver.h"

template <std::size_t N>
int Run(const char* const (&args)[N]) {
  std::vector<std::string> storage(args, args + N);
  std::vector<char*> argv{};
  argv.reserve(N + 1);

  for (std::size_t i{0}; i < N; ++i) {
    if (storage[i] == "--output" && i + 1 < N) {
      std::filesystem::create_directories(
          std::filesystem::path{storage[i + 1]}.parent_path());
    }

    argv.push_back(storage[i].data());
  }

  argv.push_back(nullptr);
  return prism::RunCommandLine(static_cast<int>(N), argv.data());
}

#endif  // PRISM_CLI_DEBUG_DRIVER_H_
