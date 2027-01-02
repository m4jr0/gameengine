// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

#include "comet/data/resource/prism/prism_resource.h"
#include "comet/tool/assetc/compiler.h"
#include "weapon.h"

namespace {
namespace assetc = comet::tool::assetc;

struct RankCodec {
  static constexpr auto kName{"game.Rank"};
  static constexpr auto kLayout{prism::PrimitiveType::kU16};
  static constexpr comet::u64 kRevision{1};
  static constexpr std::uint16_t kMaxRank{10};

  static bool Validate(const prism::schema::Value& value, std::string& error) {
    const auto& rank{std::get<prism::PrimitiveValue>(value.data)};
    if (std::get<std::uint64_t>(rank) <= kMaxRank) return true;
    error = "weapon rank exceeds 10";
    return false;
  }
};

struct GameState {
  comet::memory::Allocator* allocator{nullptr};
};

class WeaponExporter final : public assetc::AssetExporter {
 public:
  static constexpr comet::CTStringView kExtensions[]{COMET_TCHAR("weapon")};

 private:
  void PopulateFiles(assetc::ResourceFilesContext& context) const override {
    const auto* state{static_cast<const GameState*>(context.user_data)};
    if (!state || !state->allocator) return;

    std::ifstream input{
        std::filesystem::path{context.asset_descr.asset_abs_path.GetCTStr()}};
    comet::resource::PrismResource<game::Weapon> weapon{};
    if (!(input >> weapon.id >> weapon.value.damage >> weapon.value.rank)) {
      return;
    }

    if (weapon.value.rank > RankCodec::kMaxRank) return;
    auto file{comet::resource::PackPrismResource(weapon, context.allocator)};
    if (file.resource_id != comet::resource::kInvalidRawResourceId) {
      context.files.PushLast(std::move(file));
    }
  }
};
}  // namespace

int main(int argc, char** argv) {
  assetc::Compiler compiler{};
  compiler.RegisterBuiltins();
  if (!compiler.RegisterExporter<WeaponExporter>() ||
      !compiler.RegisterCodec<RankCodec>()) {
    return EXIT_FAILURE;
  }

  GameState state{};
  assetc::CompilerOptions options{
      .asset_path = "input assets",
      .resource_path = "game resources",
      .metadata_path = "game metadata",
      .hooks = {
          .user_data = &state,
          .initialize =
              [](comet::memory::Allocator& allocator, void* data) noexcept {
                static_cast<GameState*>(data)->allocator = &allocator;
                return true;
              },
          .shutdown =
              [](void* data) noexcept {
                static_cast<GameState*>(data)->allocator = nullptr;
              },
      }};
  const auto status{compiler.Run(argc, argv, options)};
  return state.allocator ? EXIT_FAILURE : status;
}
