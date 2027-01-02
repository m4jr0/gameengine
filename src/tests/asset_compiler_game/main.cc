// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

#include "comet/data/resource/prism/prism_resource.h"
#include "comet/tool/assetc/compiler.h"
#include "enchantment.h"
#include "weapon.h"

namespace {
namespace assetc = comet::tool::assetc;
namespace schema = prism::schema;

struct RankCodec {
  static constexpr auto kName{"game.Rank"};
  static constexpr auto kLayout{prism::PrimitiveType::kU16};
  static constexpr comet::u64 kRevision{1};

  static std::uint64_t GetRank(const schema::Value& value) {
    return std::get<std::uint64_t>(std::get<prism::PrimitiveValue>(value.data));
  }

  static bool Validate(const schema::Value& value, std::string& error) {
    if (GetRank(value) <= game::Rank::kMax) return true;
    error = "weapon rank exceeds 10";
    return false;
  }

  static bool Encode(
      const schema::Value& value, schema::CodecWriter& writer, std::string&) {
    const auto rank{static_cast<std::uint8_t>(GetRank(value) + 1)};
    writer.Write({&rank, 1});
    return true;
  }

  static bool Decode(
      schema::CodecReader& reader, schema::Value& value, std::string& error) {
    const auto rank{reader.Read(1).front()};
    if (rank == 0) {
      error = "reserved weapon rank";
      return false;
    }

    value.data = prism::PrimitiveValue{static_cast<std::uint64_t>(rank - 1)};
    return true;
  }
};

struct GameState {
  comet::memory::Allocator* allocator{nullptr};
};

static_assert(comet::asset::kPrismAssetType<game::Weapon>.name == "game.Weapon");

class WeaponExporter final : public assetc::AssetExporter {
 public:
  WeaponExporter() {
    compression_mode_ = comet::resource::CompressionMode::None;
  }

  static constexpr comet::CTStringView kExtensions[]{COMET_TCHAR("weapon")};

  [[nodiscard]] static constexpr assetc::AssetTypes DescribeAssetTypes(
      comet::CTStringView) {
    return {.source = comet::asset::kPrismAssetType<game::Weapon>};
  }

 private:
  void PopulateFiles(assetc::ResourceFilesContext& context) const override {
    const auto* state{static_cast<const GameState*>(context.user_data)};
    if (!state || !state->allocator) return;

    std::ifstream input{
        std::filesystem::path{context.asset_descr.asset_abs_path.GetCTStr()}};
    comet::resource::PrismResource<game::Weapon> weapon{};
    std::string name{};
    std::string balance{};
    if (!(input >> weapon.id >> name >> weapon.value.rank.value >> balance) ||
        !(input >> std::ws).eof() ||
        !weapon.value.name.Assign(name.data(), name.size())) {
      return;
    }

    const auto path{context.TrackDependency(balance)};
    if (path.IsEmpty()) return;
    std::ifstream damage{std::filesystem::path{path.GetCTStr()}};
    if (!(damage >> weapon.value.damage) || !(damage >> std::ws).eof()) {
      return;
    }

    auto file{comet::resource::PackPrismResource(weapon, context.allocator)};
    if (file.resource_id != comet::resource::kInvalidRawResourceId) {
      context.files.PushLast(std::move(file));
    }
  }
};

// Different source identities cannot claim the same extension.
class ConflictingExporter final : public assetc::AssetExporter {
 public:
  static constexpr comet::CTStringView kExtensions[]{COMET_TCHAR("weapon")};

  [[nodiscard]] static constexpr assetc::AssetTypes DescribeAssetTypes(
      comet::CTStringView) {
    return {.source = comet::asset::kPrismAssetType<game::Enchantment>};
  }

 private:
  void PopulateFiles(assetc::ResourceFilesContext&) const override {}
};

bool CheckRegistrations(assetc::Compiler& compiler, schema::BoundedUtf8 name) {
  if (compiler.RegisterExporter<WeaponExporter>() ||
      compiler.RegisterExporter<ConflictingExporter>() ||
      compiler.RegisterLayout("game.WeaponName", name) ||
      compiler.RegisterCodec<RankCodec>()) {
    return false;
  }

  // Cooking exercises Encode. Tools that reopen cooked data use Decode.
  std::ifstream input{"input assets/schemas/native.schema.json"};
  std::ostringstream stream{};
  stream << input.rdbuf();
  const schema::Source sources[]{{"native", stream.view()}};
  schema::Registry registry{};
  std::string error{};
  if (!registry.Load(sources, error)) return false;
  const auto* rank{registry.FindType(RankCodec::kName)};
  if (!rank) return false;

  const auto& codec{compiler.GetValueCodec()};
  schema::Value decoded{};
  constexpr std::uint8_t valid[]{5};
  constexpr std::uint8_t reserved[]{0};
  return codec.Deserialize(*rank, valid, decoded, error) &&
         RankCodec::GetRank(decoded) == 4 &&
         !codec.Deserialize(*rank, reserved, decoded, error) &&
         error.find("reserved weapon rank") != std::string::npos;
}
}  // namespace

int main(int argc, char** argv) {
  assetc::Compiler compiler{};
  constexpr schema::BoundedUtf8 name{game::kNameBytes};
  if (!compiler.RegisterExporter<WeaponExporter>() ||
      !compiler.RegisterLayout("game.WeaponName", name) ||
      !compiler.RegisterCodec<RankCodec>()) {
    return EXIT_FAILURE;
  }

  if (argc == 2 && std::string_view{argv[1]} == "--test-registrations") {
    return CheckRegistrations(compiler, name) ? EXIT_SUCCESS : EXIT_FAILURE;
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
