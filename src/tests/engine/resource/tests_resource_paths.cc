// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "tests_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/data/animation/animation_id.h"
#include "comet/runtime/resource/resource_file_loader.h"
#include "comet/runtime/resource/resource_handler_utils.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <fstream>
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/file_system/file_system.h"
#include "comet/core/memory/allocator/default_allocator.h"
#include "comet/core/memory/allocator/scratch_allocator.h"
#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/runtime/resource/resource_allocator.h"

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
    TString path{COMET_TCHAR("comettests_resource_io.bin")};

    Fixture() { allocator.Initialize(); }

    ~Fixture() {
      Remove(path);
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

  const CTStringView path{fixture.path};
  REQUIRE(SaveResourceFile(path, written));

  ResourceFile loaded{};
  loaded.descr = Array<u8>{&fixture.allocator};
  loaded.data = Array<u8>{&fixture.allocator};
  REQUIRE(LoadResourceFile(TString{path.GetCTStr(), path.GetLength()}, loaded));
  REQUIRE(loaded.resource_type_id == written.resource_type_id);
  CHECK(loaded.resource_id == kInvalidRawResourceId);
  REQUIRE(loaded.data.GetSize() == 2);
  REQUIRE(loaded.data[0] == 42);
  REQUIRE(loaded.data[1] == 87);

  Array<u8> file_bytes{&memory::GetDefaultAllocator()};
  REQUIRE(ReadBinaryFromFile(path, file_bytes));
  REQUIRE(file_bytes.GetSize() > 0);

  std::ofstream output;
  REQUIRE(OpenFileToWriteTo(path, output, false, true));
  REQUIRE(output.is_open());
  output.write(reinterpret_cast<const schar*>(file_bytes.GetData()),
               static_cast<std::streamsize>(file_bytes.GetSize() - 1));
  CloseFile(output);
  REQUIRE(output.good());

  REQUIRE_FALSE(
      LoadResourceFile(TString{path.GetCTStr(), path.GetLength()}, loaded));
}

TEST_CASE("Qualified animation IDs preserve the inline and scratch boundary",
          "[comet::resource]") {
  using namespace comet;
  using namespace comet::animation;

  class ScratchTracker final : public memory::Allocator {
   public:
    ScratchTracker() { memory::AttachScratchAllocator(this); }

    ~ScratchTracker() override { memory::DetachScratchAllocator(); }

    void* AllocateAligned(usize size, memory::Alignment alignment) override {
      ++allocations;
      return allocator_.AllocateAligned(size, alignment);
    }

    void Deallocate(void* ptr) override {
      ++deallocations;
      allocator_.Deallocate(ptr);
    }

    usize allocations{0};
    usize deallocations{0};

   private:
    memory::SystemAllocator allocator_{};
  };

  constexpr auto* clip{"idle"};
  const auto check_id = [](usize path_length) {
    const TString path{path_length, COMET_TCHAR('a')};
    TString expected{path};
    expected.Append(COMET_TCHAR("|idle"));
    REQUIRE(GenerateQualifiedAnimationClipId(path, clip) ==
            GenerateAnimationClipId(CTStringView{expected}));
  };

  ScratchTracker scratch{};
  check_id(506);  // 506 path chars + separator + 4 clip chars + terminator.
  REQUIRE(scratch.allocations == 0);

  check_id(507);
  REQUIRE(scratch.allocations == 1);
  REQUIRE(scratch.deallocations == 1);

  // A bounded clip view need not end at a terminator. Long names must
  // borrow the supplied allocator, leaving the thread scratch untouched.
  memory::SystemAllocator caller{};
  const TString path{507, COMET_TCHAR('a')};
  const CTStringView clip_view{COMET_TCHAR("idle-extra"), 4};
  TString expected{path};
  expected.Append(COMET_TCHAR("|idle"));
  REQUIRE(GenerateQualifiedAnimationClipId(path, clip_view, &caller) ==
          GenerateAnimationClipId(CTStringView{expected}));
  REQUIRE(scratch.allocations == 1);
}
