// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/core/id/string_id.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>

#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/core_define.h"
#include "comet/core/hash/hash.h"
#include "comet/core/memory/allocator/default_allocator.h"
#include "comet/core/memory/allocator/system_allocator.h"

TEST_CASE("StringId literals match the runtime CRC32", "[string_id]") {
  using namespace comet;
  constexpr auto id{stringid::HashLiteral("123456789")};
  static_assert(id == 0xcbf43926u);
  REQUIRE(COMET_STRING_ID("123456789") == id);
  REQUIRE(COMET_STRING_ID("test\0ignored") ==
          stringid::HashLiteral("test\0ignored"));
  REQUIRE(COMET_STRING_ID("\x80\xff") == stringid::HashLiteral("\x80\xff"));
}

#ifdef COMET_LABELIZE_STRING_IDS
namespace {
using namespace comet;

class CountingAllocator final : public memory::Allocator {
 public:
  usize allocation_count{0};
  usize deallocation_count{0};

  void* AllocateAligned(usize size, memory::Alignment alignment) override {
    ++allocation_count;
    return system_.AllocateAligned(size, alignment);
  }

  void Deallocate(void* pointer) override {
    ++deallocation_count;
    system_.Deallocate(pointer);
  }

 private:
  memory::SystemAllocator system_{};
};

struct LabelCleanup {
  ~LabelCleanup() {
    stringid::DestroyLabels();
    memory::DetachDefaultAllocator();
  }
};
}  // namespace

TEST_CASE("StringId debug labels use the explicit backing allocator",
          "[string_id]") {
  using namespace comet;
  CountingAllocator default_allocator{};
  CountingAllocator label_allocator{};
  memory::AttachDefaultAllocator(&default_allocator);
  LabelCleanup cleanup{};
  const auto early_id{COMET_STRING_ID("early_name")};
  REQUIRE(default_allocator.allocation_count == 0);
  REQUIRE(std::string_view{COMET_STRING_ID_LABEL(early_id)} != "early_name");

  stringid::InitializeLabels(label_allocator);
  stringid::RegisterLabel(early_id, "early_name");
  const auto late_id{COMET_STRING_ID("late_name")};
  REQUIRE(std::string_view{COMET_STRING_ID_LABEL(early_id)} == "early_name");
  REQUIRE(std::string_view{COMET_STRING_ID_LABEL(late_id)} == "late_name");
  REQUIRE(label_allocator.allocation_count == 1);

  stringid::DestroyLabels();
  REQUIRE(label_allocator.deallocation_count == 1);
  REQUIRE(default_allocator.allocation_count == 0);
  REQUIRE(default_allocator.deallocation_count == 0);
  REQUIRE(std::string_view{COMET_STRING_ID_LABEL(late_id)} != "late_name");
}
#endif  // COMET_LABELIZE_STRING_IDS
