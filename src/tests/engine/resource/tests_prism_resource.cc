// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "catch2/catch_test_macros.hpp"
#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/runtime/conf/conf_manager.h"
#include "comet/runtime/conf/config_keys.h"
#include "comet/runtime/resource/resource_manager.h"
#include "player.h"

namespace {
using namespace comet;
using namespace comet::resource;

struct PrismFixture {
  ResourceManager& manager{ResourceManager::Get()};
  TString previous{conf::ConfManager::Get().GetTStr(conf::kResourceRootPath)};

  PrismFixture() {
    conf::ConfManager::Get().SetTStr(
        conf::kResourceRootPath, COMET_TCHAR("resources"));
    manager.Initialize();
  }

  ~PrismFixture() {
    manager.Shutdown();
    conf::ConfManager::Get().SetTStr(
        conf::kResourceRootPath, previous.GetCTStr());
  }
};

TEST_CASE_METHOD(
    PrismFixture, "Cooked Prism data loads through typed resource slots",
    "[resource][prism]") {
  using Player = PrismResource<game::Player>;
  static_assert(Player::kResourceTypeName == "game.Player");
  static_assert(
      Player::kResourceTypeId == stringid::HashLiteral("prism:game.Player"));

  CHECK_FALSE(manager.GetPrism<game::Player>());
  auto* players{manager.RegisterPrism<game::Player>()};
  REQUIRE(players);
  CHECK(manager.RegisterPrism<game::Player>() == players);
  CHECK(manager.GetPrism<game::Player>() == players);
  auto* stats{manager.RegisterPrism<game::Stats>()};
  REQUIRE(stats);
  const auto path{COMET_CTSTRING_VIEW("hero.cdata")};
  const auto id{GenerateResourceIdFromPath<Player>(path)};
  const auto first{players->Load(path)};
  REQUIRE(first);
  const auto second{players->Load(id)};
  REQUIRE(first == second);
  const auto* player{players->Get(first)};
  REQUIRE(player);
  CHECK(player->GetId() == id);
  CHECK(player->life_span == ResourceLifeSpan::Manual);
  CHECK(player->value.stats.health == 100);
  CHECK(player->value.name == COMET_TCHAR("A"));
  REQUIRE(player->value.slots.GetSize() == 1);
  CHECK(player->value.slots[0][0] == 2);
  CHECK(player->value.slots[0][1] == 3);
  CHECK(player->value.scale == math::Vec3{1.0f});
  CHECK(player->value.local == math::Mat2{1.0f});
  CHECK(player->value.initial.w == 1.0f);
  CHECK(player->value.rotation.x == 1.0f);
  CHECK_FALSE(player->value.material);
  CHECK(player->value.parent == entity::kInvalidEntityId);

  const auto scene{players->Load(id, ResourceLifeSpan::Scene)};
  REQUIRE(scene);
  CHECK(first != scene);
  CHECK(
      players->Get(scene)->value.slots.GetAllocator() !=
      player->value.slots.GetAllocator());
  players->Unload(scene);
  players->Unload(first);
  CHECK(players->Get(second) == player);
  players->Unload(second);
  CHECK_FALSE(players->Get(first));

  // Shutdown must reclaim a resident with more than one outstanding reference.
  const auto global{players->Load(path, ResourceLifeSpan::Global)};
  REQUIRE(global);
  CHECK(global == players->Load(id, ResourceLifeSpan::Global));
}

TEST_CASE_METHOD(
    PrismFixture, "Prism records require exact type, identity and payload",
    "[resource][prism]") {
  memory::SystemAllocator allocator{};
  using Player = PrismResource<game::Player>;
  auto* players{manager.RegisterPrism<game::Player>()};
  REQUIRE(players);
  const auto handle{players->Load(COMET_CTSTRING_VIEW("hero.cdata"))};
  REQUIRE(handle);
  auto file{players->Pack(*players->Get(handle), CompressionMode::None)};
  players->Unload(handle);
  Player decoded{};
  REQUIRE(TryUnpackPrismResource(file, &allocator, decoded));
  REQUIRE(decoded.value.slots.GetSize() == 1);
  const auto id{decoded.id};
  decoded.value.stats.health = 7;

  SECTION("descriptor") { file.descr[0] ^= 1; }
  SECTION("type ID") { file.resource_type_id ^= 1; }
  SECTION("embedded ID") { file.data[0] ^= 1; }
  SECTION("embedded type") { file.data[sizeof(RawResourceId)] ^= 1; }
  SECTION("truncated record") {
    file.data.Resize(--file.data_size);
    --file.packed_data_size;
  }
  SECTION("trailing bytes") {
    file.data.PushLast(u8{0});
    ++file.data_size;
    ++file.packed_data_size;
  }
  CHECK_FALSE(TryUnpackPrismResource(file, &allocator, decoded));
  CHECK(decoded.id == id);
  CHECK(decoded.value.stats.health == 7);
  REQUIRE(decoded.value.slots.GetSize() == 1);
  CHECK(decoded.value.slots[0][1] == 3);
}
}  // namespace
