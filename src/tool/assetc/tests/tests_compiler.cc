// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/tool/assetc/compiler.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <chrono>
#include <filesystem>
#include <fstream>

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

namespace {
using namespace comet;
using namespace comet::tool::assetc;

class WeaponExporter final : public AssetExporter {
 public:
  static constexpr std::string_view kReferenceKind{"weapon"};
  static constexpr CTStringView kExtensions[]{
      COMET_TCHAR("weapon"), COMET_TCHAR("disabled")};

  inline static int exports{0};
  inline static int instances{0};
  inline static int revision{1};

  WeaponExporter() {
    compression_mode_ = resource::CompressionMode::None;
    ++instances;
  }
  ~WeaponExporter() override { --instances; }

  bool IsCompatible(CTStringView extension) const override {
    return extension != COMET_TCHAR("disabled");
  }

  bool AreInputsCurrent(const nlohmann::json& metadata) const override {
    return metadata.value("weapon_revision", 0) == revision;
  }

 private:
  void PopulateFiles(ResourceFilesContext& context) const override {
    ++exports;
    const auto path{context.TrackDependency("damage.txt")};
    if (path.IsEmpty()) return;
    std::ifstream input{std::filesystem::path{path.GetCTStr()}};
    int damage{0};
    if (!(input >> damage)) return;

    context.asset_descr.metadata["weapon_revision"] = revision;
    Array<u8> bytes{context.allocator};
    bytes.PushLast(static_cast<u8>(damage));
    resource::ResourceFile file{
        .resource_id = 42,
        .resource_type_id = 12,
        .descr = Array<u8>{context.allocator},
        .data = Array<u8>{context.allocator},
    };
    constexpr u8 kWeaponDescriptor[]{1};
    if (resource::TryPackResourceBlocks(
            file, kWeaponDescriptor, sizeof(kWeaponDescriptor), bytes)) {
      context.files.PushLast(std::move(file));
    }
  }
};

struct DialogueExporter : AssetExporter {
  static constexpr CTStringView kExtensions[]{COMET_TCHAR("dialogue")};
  void PopulateFiles(ResourceFilesContext& context) const override {
    context.source_only = true;
  }
};

struct DuplicateKind : DialogueExporter {
  static constexpr std::string_view kReferenceKind{"weapon"};
};

struct OverlappingExtensions : DialogueExporter {
  static constexpr CTStringView kExtensions[]{
      COMET_TCHAR("dialogue"), COMET_TCHAR("weapon")};
};

struct DuplicateExtension : DialogueExporter {
  static constexpr CTStringView kExtensions[]{
      COMET_TCHAR("dialogue"), COMET_TCHAR("dialogue")};
};

struct BuiltinConflict : DialogueExporter {
  static constexpr CTStringView kExtensions[]{COMET_TCHAR("fbx")};
};

struct ReservedExtension : DialogueExporter {
  static constexpr CTStringView kExtensions[]{COMET_TCHAR("meta")};
};

struct InvalidExtension : DialogueExporter {
  static constexpr CTStringView kExtensions[]{COMET_TCHAR(".weapon")};
};
}  // namespace

TEST_CASE("Exporter registration rejects conflicts atomically", "[assetc]") {
  Compiler compiler{};
  compiler.RegisterBuiltins();
  REQUIRE(compiler.RegisterExporter<WeaponExporter>());
  CHECK_FALSE(compiler.RegisterExporter<WeaponExporter>());
  CHECK_FALSE(compiler.RegisterExporter<DuplicateKind>());
  CHECK_FALSE(compiler.RegisterExporter<OverlappingExtensions>());
  CHECK_FALSE(compiler.RegisterExporter<DuplicateExtension>());
  CHECK_FALSE(compiler.RegisterExporter<BuiltinConflict>());
  CHECK_FALSE(compiler.RegisterExporter<ReservedExtension>());
  CHECK_FALSE(compiler.RegisterExporter<InvalidExtension>());
  CHECK(compiler.RegisterExporter<DialogueExporter>());
  CHECK(WeaponExporter::instances == 0);
}

TEST_CASE("Custom exporters participate in incremental cooking", "[assetc]") {
  namespace fs = std::filesystem;
  // Only write test assets in the working directory prepared by CMake.
  REQUIRE(fs::is_regular_file("input assets/test.vk.vert"));
  fs::create_directories("game");
  std::ofstream{"game/rifle.WEAPON"} << "rifle";
  std::ofstream{"game/ignored.disabled"} << "excluded";
  std::ofstream{"game/damage.txt"} << "7";

  Compiler compiler{};
  REQUIRE(compiler.RegisterExporter<WeaponExporter>());
  CompilerOptions options{
      .asset_path = "game",
      .resource_path = "game-resources",
      .metadata_path = "game-metadata",
      .force = true,
  };
  WeaponExporter::exports = 0;
  REQUIRE(compiler.Compile(options));
  CHECK(WeaponExporter::instances == 0);
  CHECK_FALSE(compiler.RegisterExporter<DialogueExporter>());
  CHECK_FALSE(fs::exists("game-metadata/ignored.disabled.meta"));
  CHECK(WeaponExporter::exports == 1);

  options.force = false;
  REQUIRE(compiler.Compile(options));
  CHECK(WeaponExporter::exports == 1);

  const auto stamp{fs::last_write_time("game/damage.txt")};
  std::ofstream{"game/damage.txt"} << "19";
  fs::last_write_time("game/damage.txt", stamp - std::chrono::seconds{5});
  REQUIRE(compiler.Compile(options));
  CHECK(WeaponExporter::exports == 2);

  memory::SystemAllocator allocator{};
  resource::ResourceFile file{
      .descr = Array<u8>{&allocator},
      .data = Array<u8>{&allocator},
  };
  REQUIRE(resource::ReadResourceFile(COMET_TCHAR("game-resources/42"), file));
  REQUIRE(file.data.GetSize() == 1);
  CHECK(file.data[0] == 19);

  ++WeaponExporter::revision;
  REQUIRE(compiler.Compile(options));
  CHECK(WeaponExporter::exports == 3);

  const auto metadata{fs::last_write_time("game-metadata/rifle.WEAPON.meta")};
  REQUIRE(fs::remove("game/damage.txt"));
  CHECK_FALSE(compiler.Compile(options));
  CHECK(fs::last_write_time("game-metadata/rifle.WEAPON.meta") == metadata);
  CHECK(WeaponExporter::instances == 0);
}
