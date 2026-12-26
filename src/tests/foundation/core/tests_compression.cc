// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/compression/compression.h"
#include "comet/core/memory/allocator/system_allocator.h"

TEST_CASE("Checked LZ4 blocks publish only exact results",
          "[comet][compression]") {
  using namespace comet;
  memory::SystemAllocator allocator{};
  Array<u8> packed{&allocator}, decoded{&allocator};
  const u8 input[]{7, 2, 5, 6, 8};
  REQUIRE(TryCompressLz4(input, sizeof(input), packed));
  REQUIRE(TryDecompressLz4(packed, sizeof(input), decoded));
  CHECK_FALSE(TryDecompressLz4(packed, sizeof(input) + 1, decoded));
  CHECK_FALSE(TryDecompressLz4(packed, sizeof(input) - 1, decoded));
  CHECK_FALSE(TryCompressLz4(nullptr, 1, decoded));
  REQUIRE(decoded.GetSize() == sizeof(input));
  for (usize i{0}; i < sizeof(input); ++i) CHECK(decoded[i] == input[i]);
  CHECK(AreValidLz4BlockSizes(1, 256));
  CHECK_FALSE(AreValidLz4BlockSizes(1, 257));
  CHECK(AreValidLz4BlockSizes(kLz4MaxIntSize, kLz4MaxIntSize));
  CHECK_FALSE(AreValidLz4BlockSizes(kLz4MaxIntSize + 1, 1));
  CHECK_FALSE(AreValidLz4BlockSizes(kLz4MaxIntSize, kLz4MaxIntSize + 1));
}
