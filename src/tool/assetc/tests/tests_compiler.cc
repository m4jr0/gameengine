// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/tool/assetc/compiler.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <filesystem>

#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

TEST_CASE(
    "A standalone tool can cook and refresh through the public API",
    "[assetc]") {
  namespace fs = std::filesystem;
  using namespace comet::tool::assetc;

  REQUIRE(fs::is_regular_file("input assets/test.vk.vert"));

  Compiler compiler{};
  CompilerOptions options{
      .asset_path = "input assets",
      .resource_path = "input assets/output",
      .metadata_path = "metadata",
  };
  REQUIRE_FALSE(compiler.Compile(options));
  REQUIRE_FALSE(fs::exists("input assets/output"));

  options.resource_path = "resources";
  options.force = true;
  REQUIRE(compiler.Compile(options));
  REQUIRE_FALSE(fs::is_empty("resources"));
  REQUIRE(fs::is_regular_file("metadata/test.vk.vert.meta"));

  const auto timestamp{fs::last_write_time("metadata/library.meta")};
  options.force = false;
  REQUIRE(compiler.Compile(options));
  CHECK(fs::last_write_time("metadata/library.meta") == timestamp);
}
