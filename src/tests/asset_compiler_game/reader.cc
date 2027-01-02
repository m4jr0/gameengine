// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/data/resource/prism/prism_resource.h"
#include "comet/data/resource/scene/scene_resource.h"
#include "enchantment.h"
#include "loadout.h"
#include "weapon.h"

namespace {
using namespace comet;
using namespace comet::resource;
using WeaponResource = PrismResource<game::Weapon>;
using ModelRef = AssetRef<asset::Model>;
static_assert(sizeof(ModelRef) == sizeof(TString));
static_assert(reflection::Reflected<ModelRef>);
static_assert(!is_same_v<ModelRef, AssetRef<asset::Texture>>);
static_assert(ModelRef::GetAssetType() == asset::kModel);
static_assert(AssetRef<game::Weapon>::GetAssetType() ==
              asset::kPrismAssetType<game::Weapon>);
static_assert(AssetRef<>::kIsUnrestricted);

bool Read(RawResourceId id, memory::Allocator* allocator, ResourceFile& file) {
  tchar name[GetCharCount<RawResourceId>() + 1]{};
  usize length{0};
  ConvertToStr(id, name, sizeof(name) / sizeof(tchar), &length);
  file.descr = Array<u8>{allocator};
  file.data = Array<u8>{allocator};
  return ReadResourceFile(TString{COMET_TCHAR("game resources")} / name, file);
}

bool Matches(
    const game::Weapon& weapon, std::string_view name, u32 damage, u16 rank) {
  return std::string_view{weapon.name.data, weapon.name.length} == name &&
         weapon.damage == damage &&
         weapon.rank.value == rank;
}

bool CheckExport(memory::Allocator* allocator, u32 damage) {
  ResourceFile file{};
  WeaponResource weapon{};
  return Read(42, allocator, file) &&
         TryUnpackPrismResource(file, allocator, weapon) &&
         weapon.id == 42 &&
         Matches(weapon.value, "Axe", damage, 3);
}

bool CheckEnchantment(
    memory::Allocator* allocator, const AssetRef<game::Enchantment>& ref) {
  using EnchantmentResource = PrismResource<game::Enchantment>;
  const auto id{GenerateResourceIdFromPath<EnchantmentResource>(ref.path)};
  ResourceFile file{};
  EnchantmentResource enchantment{};
  return Read(GetRaw(id), allocator, file) &&
         TryUnpackPrismResource(file, allocator, enchantment) &&
         enchantment.GetId() == id &&
         enchantment.value.bonus == 5;
}

bool CheckData(memory::Allocator* allocator) {
  const auto id{
      GenerateResourceIdFromPath<WeaponResource>(COMET_TCHAR("sword.cdata"))};
  ResourceFile file{};
  WeaponResource sword{};
  if (!Read(GetRaw(id), allocator, file) ||
      !TryUnpackPrismResource(file, allocator, sword) ||
      sword.GetId() != id ||
      !Matches(sword.value, "Sword", 17, 4) ||
      sword.value.appearance.path != COMET_TCHAR("blade.cprefab") ||
      sword.value.enchantment.path != COMET_TCHAR("fire.cdata") ||
      !CheckEnchantment(allocator, sword.value.enchantment)) {
    return false;
  }

  // The game's static serializer must reproduce the dynamic codec's bytes.
  const auto packed{PackPrismResource(sword, allocator)};
  if (packed.data.GetSize() != file.data.GetSize() ||
      !std::equal(packed.data.begin(), packed.data.end(), file.data.begin())) {
    return false;
  }

  // The last byte encodes rank + 1. Reject a reserved byte without publishing
  // a partially decoded weapon.
  auto& rank{file.data[file.data.GetSize() - 1]};
  if (rank != 5) return false;
  rank = 0;
  return !TryUnpackPrismResource(file, allocator, sword) &&
         Matches(sword.value, "Sword", 17, 4);
}

bool CheckScene(memory::Allocator* allocator) {
  const auto id{
      GenerateResourceIdFromPath<SceneResource>(COMET_TCHAR("arena.cscene"))};
  ResourceFile file{};
  SceneResource scene{};
  if (!Read(GetRaw(id), allocator, file) ||
      !TryUnpackSceneResource(file, allocator, scene) ||
      scene.GetId() != id ||
      scene.entities.GetSize() != 1 ||
      scene.components.GetSize() != 1) {
    return false;
  }

  const auto& table{scene.components[0]};
  if (GetComponentName(table) != "game.Loadout" ||
      table.entity_indices.GetSize() != 1 ||
      table.entity_indices[0] != 0) {
    return false;
  }

  const auto size{table.data.GetSize()};
  serialization::BinaryReader reader{
      table.data.GetData(), size, allocator, GetPrismStorageBudget(size), size};
  game::Loadout loadout{};
  if (!serialization::Deserialize(reader, loadout) ||
      reader.GetRemainingSize() != 0 ||
      !game::ValidatePrism(loadout) ||
      loadout.primary.path != COMET_TCHAR("axe.weapon") ||
      loadout.secondary.path != COMET_TCHAR("sword.cdata") ||
      loadout.inventory.GetSize() != 2 ||
      loadout.inventory[0].path != COMET_TCHAR("dagger.weapon") ||
      loadout.inventory[1].path != COMET_TCHAR("axe.weapon") ||
      !Matches(loadout.fallback, "Blade", 7, 10)) {
    return false;
  }

  auto& equipment{loadout.equipment};
  const auto& presets{equipment.presets};
  if (!equipment.model.path.IsEmpty() || !equipment.icon.path.IsEmpty() ||
      equipment.preview.path != COMET_TCHAR("sword.cdata") ||
      presets.GetSize() != 2 ||
      presets[0][0].path != COMET_TCHAR("axe.weapon") ||
      presets[0][1].path != COMET_TCHAR("sword.cdata") ||
      presets[1][0].path != COMET_TCHAR("dagger.weapon") ||
      presets[1][1].path != COMET_TCHAR("bow.weapon")) {
    return false;
  }

  loadout.inventory[1].path = COMET_TCHAR("../sword.cdata");
  if (game::ValidatePrism(loadout)) return false;
  loadout.inventory[1].path = COMET_TCHAR("");
  return !game::ValidatePrism(loadout);
}
}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) return EXIT_FAILURE;
  const std::string_view expected{argv[1]};
  comet::u32 damage{0};
  const auto end{expected.data() + expected.size()};
  const auto parsed{std::from_chars(expected.data(), end, damage)};
  if (parsed.ec != std::errc{} || parsed.ptr != end) return EXIT_FAILURE;

  comet::memory::SystemAllocator allocator{};
  if (!CheckExport(&allocator, damage)) {
    std::fputs("Invalid custom weapon export\n", stderr);
  } else if (!CheckData(&allocator)) {
    std::fputs("Incompatible Prism weapon resource\n", stderr);
  } else if (!CheckScene(&allocator)) {
    std::fputs("Incompatible scene loadout\n", stderr);
  } else {
    return EXIT_SUCCESS;
  }
  return EXIT_FAILURE;
}
