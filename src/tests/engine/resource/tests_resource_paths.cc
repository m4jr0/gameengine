// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include <filesystem>

#include "catch2/catch_test_macros.hpp"

#include "comet/core/memory/allocator/default_allocator.h"
#include "comet/runtime/resource/resource_allocator.h"
#include "comet/runtime/resource/resource_file_loader.h"
#include "comet/runtime/resource/resource_handler_utils.h"

TEST_CASE("Resource loads keep independent paths across fiber yields",
          "[comet::resource]") {
  using comet::resource::internal::GenerateResourceAbsPath;
  const comet::CTStringView root{COMET_TCHAR("long_directory/resources")};
  const auto& first{GenerateResourceAbsPath(root, 17)};
  const auto& second{GenerateResourceAbsPath(root, 4000000001u)};

  // A later load on the same thread must not overwrite the first path.
  REQUIRE(first == (root / COMET_TCHAR("17")));
  REQUIRE(second == (root / COMET_TCHAR("4000000001")));
  REQUIRE(first.GetCTStr() != second.GetCTStr());
}

TEST_CASE("Resource I/O leaves fiber-only allocation on the caller",
          "[comet::resource]") {
  using namespace comet;
  using namespace comet::resource;

  struct Fixture {
    resource::internal::ResourceAllocator allocator{};
    std::filesystem::path path{"comettests_resource_io.bin"};

    Fixture() { allocator.Initialize(); }
    ~Fixture() {
      std::error_code error;
      std::filesystem::remove(path, error);
      allocator.Destroy();
    }
  } fixture;

  ResourceFile written{};
  written.resource_type_id = 7;
  written.data = Array<u8>{&memory::GetDefaultAllocator()};
  written.data.PushLast(42);
  written.data.PushLast(87);
  written.data_size = written.data.GetSize();
  written.packed_data_size = written.data_size;

  const CTStringView path{fixture.path.c_str()};
  REQUIRE(SaveResourceFile(path, written));

  ResourceFile loaded{};
  loaded.descr = Array<u8>{&fixture.allocator};
  loaded.data = Array<u8>{&fixture.allocator};
  REQUIRE(LoadResourceFile(TString{path.GetCTStr(), path.GetLength()}, loaded));
  REQUIRE(loaded.resource_type_id == written.resource_type_id);
  REQUIRE(loaded.data.GetSize() == 2);
  REQUIRE(loaded.data[0] == 42);
  REQUIRE(loaded.data[1] == 87);

  std::filesystem::resize_file(fixture.path,
                               std::filesystem::file_size(fixture.path) - 1);
  REQUIRE_FALSE(LoadResourceFile(TString{path.GetCTStr(), path.GetLength()}, loaded));
}
