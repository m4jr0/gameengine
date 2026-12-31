// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/core/string/c_string.h"
#include "comet/runtime/conf/conf_manager.h"
#include "comet/runtime/conf/config_keys.h"
#include "comet/runtime/continuation/continuation_manager.h"
#include "comet/runtime/entity/entity_manager.h"
#include "comet/runtime/frame/frame_manager.h"
#include "comet/runtime/geometry/geometry_manager.h"
#include "comet/runtime/resource/resource_manager.h"
#include "comet/runtime/scene/scene_manager.h"
#include "links.h"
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
  const auto compressed{players->Pack(decoded, CompressionMode::Lz4)};
  REQUIRE_FALSE(compressed.data.IsEmpty());
  Player copy{};
  REQUIRE(TryUnpackPrismResource(compressed, &allocator, copy));
  REQUIRE(copy.id == id);
  REQUIRE(copy.value.slots.GetSize() == 1);
  decoded.value.stats.health = 7;
  CHECK_FALSE(TryUnpackPrismResource(
      file, &allocator, decoded, {.storage = 0}));
  CHECK(decoded.value.stats.health == 7);
  STATIC_REQUIRE(GetPrismStorageBudget(kUSizeMax) == 0);
  STATIC_REQUIRE(GetPrismStorageBudget(64, 0) == 0);
  STATIC_REQUIRE(GetPrismStorageBudget(64, 4) == 256);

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

struct PartyFixture : PrismFixture {
  scene::SceneManager& scenes{scene::SceneManager::Get()};
  entity::EntityManager& entities{entity::EntityManager::Get()};

  PartyFixture() {
    geometry::GeometryManager::Get().Initialize();
    ContinuationManager::Get().Initialize();
    frame::FrameManager::Get().Initialize();
    scenes.Initialize();
  }

  void Advance() {
    entities.Flush();
    ContinuationManager::Get().Poll(ContinuationPhase::AfterEndFrame);
    scenes.Update();
  }

  ~PartyFixture() {
    const auto& instance{scenes.GetSceneInstance()};
    if (instance.GetState() == scene::SceneInstanceState::Loading) Advance();
    if (instance.GetState() == scene::SceneInstanceState::Loaded)
      (void)scenes.UnloadSceneResource();
    if (instance.GetState() == scene::SceneInstanceState::Unloading) Advance();
    scenes.Shutdown();
    frame::FrameManager::Get().Shutdown();
    ContinuationManager::Get().Shutdown();
    geometry::GeometryManager::Get().Shutdown();
  }
};

TEST_CASE("Scene relationship rules inspect the selected owner",
          "[prism][scene]") {
  memory::SystemAllocator allocator{};
  SceneResource scene_data{};
  scene_data.entities = Array<SceneResourceEntity>{&allocator};
  scene_data.entities.Resize(2);
  scene_data.cameras = Array<SceneResourceCamera>{&allocator};
  auto& camera{scene_data.cameras.EmplaceLast()};
  camera.entity_index = 1;
  camera.data.is_main = true;

  const scene::SceneComponentContext first{scene_data, 0, 2};
  const scene::SceneComponentContext second{scene_data, 1, 1};
  using Camera = scene::RequireComponent<SceneResourceCamera>;
  using NoCamera = scene::ExcludeComponent<SceneResourceCamera>;
  using Rules = scene::ComponentRelationships<Camera, scene::SingleOwner>;
  const auto missing{Rules::Validate(first)};
  REQUIRE_FALSE(missing);
  REQUIRE(missing.related_component != nullptr);
  CHECK(AreStringsEqual(missing.related_component,
                        "comet.resource.SceneResourceCamera"));
  CHECK(AreStringsEqual(missing.reason, "missing required component"));
  CHECK(NoCamera::Validate(first));
  CHECK(Camera::Validate(second));
  const auto conflict{NoCamera::Validate(second)};
  REQUIRE_FALSE(conflict);
  CHECK(AreStringsEqual(conflict.reason, "excluded component present"));
  CHECK(AreStringsEqual(conflict.related_component, missing.related_component));
  CHECK_FALSE(scene::SingleOwner::Validate(first));
  CHECK(scene::SingleOwner::Validate(second));
  CHECK(first.Find<SceneResourceCamera>(1) == &camera);
  CHECK_FALSE(first.Find<SceneResourceCamera>(kSceneRootIndex));
  CHECK_FALSE(first.Find<game::Stats>());
}

// Keep only the values the game needs after the attachment fence. The
// generated arrays and strings belong to the temporary decoded table.
struct Patrol {
  scene::SceneEntityId destination{};
  game::LinkMode mode{game::LinkMode::Wait};
  u8 speed{0};
};

struct ControllerHandler {
  static bool Validate(
      const scene::SceneComponentContext& context,
      const game::Controller& controller) {
    if (controller.groups.GetSize() != 1 ||
        controller.label != COMET_TCHAR("00000000-0000-0000-0000-000000000012"))
      return false;
    const bool patrol{controller.mode == game::LinkMode::Patrol};
    const auto& targets{controller.groups[0].targets};
    if (targets[patrol ? 0 : 1] != context.GetEntity().id) return false;
    const auto& paths{controller.paths};
    if (patrol) return paths.GetSize() == 1 && paths[0] == COMET_TCHAR("b.txt");
    return paths.GetSize() == 2 &&
           paths[0] == COMET_TCHAR("a.txt") &&
           paths[1] == COMET_TCHAR("a.txt");
  }

  static bool Attach(
      const scene::SceneComponentContext&, entity::EntityId id,
      const game::Controller& controller) {
    const auto index{controller.mode == game::LinkMode::Patrol ? 1u : 0u};
    entity::EntityManager::Get().AddComponents(
        id, Patrol{
                controller.groups[0].targets[index], controller.mode,
                controller.speed});
    return true;
  }
};

// The cooker runs this case separately in the nested prefab fixture.
TEST_CASE_METHOD(
    PartyFixture, "Game links load from cooked resources alone",
    "[.][game-links]") {
  const auto baseline{entities.GetEntityCount()};
  const auto& instance{scenes.GetSceneInstance()};
  const auto path{COMET_CTSTRING_VIEW("outer.cscene")};
  REQUIRE_FALSE(scenes.LoadSceneResource(path));
  REQUIRE(instance.GetState() == scene::SceneInstanceState::Empty);
  REQUIRE_FALSE(entities.HasPendingStructuralChanges());
  REQUIRE((scenes.RegisterComponent<game::Controller, ControllerHandler>()));
  REQUIRE(scenes.LoadSceneResource(path));
  Advance();
  REQUIRE(instance.GetState() == scene::SceneInstanceState::Loaded);
  REQUIRE(entities.GetEntityCount() == baseline + 4);

  const auto check{[&](u64 owner, u64 destination, game::LinkMode mode,
                       u8 speed) {
    const auto* patrol{
        entities.GetComponent<Patrol>(instance.GetEntity({0, owner}))};
    REQUIRE(patrol);
    CHECK(patrol->mode == mode);
    CHECK(patrol->speed == speed);
    CHECK(patrol->destination == scene::SceneEntityId{0, destination});
    CHECK(instance.GetEntity(patrol->destination) != entity::kInvalidEntityId);
  }};
  // The schema-only update changes the default from 3 to 6. The explicit
  // override on the other instance still wins.
  check(0x31, 0x32, game::LinkMode::Wait, 6);
  check(0x41, 0x42, game::LinkMode::Patrol, 7);
  REQUIRE(scenes.UnloadSceneResource());
  Advance();
  CHECK(instance.GetState() == scene::SceneInstanceState::Empty);
  CHECK(entities.GetEntityCount() == baseline);
}

// Exercise an actual game resource through the shared scene load batch.
// Player sorts first on disk but must run after Stats.
struct OrderedStats {
  static inline usize attached{0};
  static inline bool prepared{false};

  bool Prepare(const Array<game::Stats>& values) {
    prepared = !values.IsEmpty();
    return prepared;
  }

  bool Attach(const scene::SceneComponentContext&, entity::EntityId,
              const game::Stats&) {
    ++attached;
    return prepared;
  }
};

struct OrderedPlayer {
  using After = scene::After<game::Stats>;
  using Handler = PrismResourceHandler<game::Player>;
  static inline usize active{0};
  static inline bool allow{false};

  explicit OrderedPlayer(memory::Allocator& allocator) : players{allocator} {
    ++active;
  }
  ~OrderedPlayer() { --active; }

  void Collect(const Array<game::Player>& values, scene::SceneLoadBatch& batch) {
    for ([[maybe_unused]] const auto& value : values) players.Add(id);
    players.Queue(batch, *ResourceManager::Get().GetPrism<game::Player>());
  }

  bool Prepare(const Array<game::Player>& values) {
    count = values.GetSize();
    return OrderedStats::prepared && players.Get(id).value.stats.health == 100 &&
           allow;
  }

  bool Attach(const scene::SceneComponentContext&, entity::EntityId,
              const game::Player&) {
    return count != 0 && OrderedStats::attached == count;
  }

  scene::SceneDependencies<Handler> players;
  Handler::Id id{GenerateResourceIdFromPath<PrismResource<game::Player>>(
      COMET_CTSTRING_VIEW("hero.cdata"))};
  usize count{0};
};

struct CyclicStats : OrderedStats {
  using After = scene::After<game::Player>;
};

void CheckHandlerOrder(PartyFixture& fixture) {
  const auto id{GenerateResourceIdFromPath<SceneResource>(
      COMET_CTSTRING_VIEW("party.cscene"))};
  REQUIRE(fixture.manager.RegisterPrism<game::Player>());
  memory::SystemAllocator allocator{};
  scene::SceneComponentRegistry registry{allocator};
  scene::SceneInstance instance{allocator};

  // Cycles fail before collection or publication.
  REQUIRE((registry.Register<game::Player, OrderedPlayer>()));
  REQUIRE((registry.Register<game::Stats, CyclicStats>()));
  CHECK_FALSE(instance.Instantiate(id, &registry));
  CHECK_FALSE(OrderedStats::prepared);
  CHECK(OrderedPlayer::active == 0);
  CHECK_FALSE(fixture.entities.HasPendingStructuralChanges());

  // Failure releases the per-load handler and permits a retry.
  registry.Clear();
  REQUIRE((registry.Register<game::Player, OrderedPlayer>()));
  REQUIRE((registry.Register<game::Stats, OrderedStats>()));
  CHECK_FALSE(instance.Instantiate(id, &registry));
  CHECK(OrderedStats::prepared);
  CHECK(OrderedStats::attached == 0);
  CHECK(OrderedPlayer::active == 0);
  CHECK_FALSE(fixture.entities.HasPendingStructuralChanges());

  OrderedStats::prepared = false;
  OrderedPlayer::allow = true;
  REQUIRE(instance.Instantiate(id, &registry));
  CHECK(OrderedStats::attached == 2);
  CHECK(OrderedPlayer::active == 0);
  fixture.Advance();
  instance.Update();
  REQUIRE(instance.Unload());
  fixture.Advance();
  instance.Update();
}

struct PlayerTag {};
struct PlayerHandler {
  using Relationships = scene::ComponentRelationships<
      scene::RequireComponent<game::Stats>,
      scene::ExcludeComponent<SceneResourceLight>>;

  static bool Validate(
      const scene::SceneComponentContext& context, const game::Player& player) {
    // Player sorts before Stats. Read both the override and its parent.
    const auto parent{context.GetEntity().parent_index};
    if (parent != kSceneRootIndex) {
      const auto* inherited{context.Find<game::Stats>(parent)};
      const auto* own{context.Find<game::Stats>()};
      if (!inherited || !own || own->health >= inherited->health) return false;
    }
    return scene::IsValid(context.GetEntity().id) &&
           player.name == COMET_TCHAR("A") &&
           player.slots.GetSize() == 1 &&
           player.slots[0][1] == 3;
  }

  static bool Attach(
      const scene::SceneComponentContext& context, entity::EntityId id,
      const game::Player&) {
    if (!context.Has<game::Stats>()) return false;
    entity::EntityManager::Get().AddComponents(id, PlayerTag{});
    return true;
  }
};

struct StatsHandler {
  static inline u16 minimum_health{100};
  static inline bool allow_attachment{false};

  static bool Validate(
      const scene::SceneComponentContext& context, const game::Stats& stats) {
    return context.Has<game::Player>() && stats.health >= minimum_health;
  }
  static bool Attach(
      const scene::SceneComponentContext&, entity::EntityId id,
      const game::Stats& stats) {
    if (!allow_attachment) return false;
    entity::EntityManager::Get().AddComponents(id, stats);
    return true;
  }
};

TEST_CASE_METHOD(
    PartyFixture,
    "Game tables validate before entity reservation and attach through the "
    "scene fence",
    "[prism][scene]") {
  const auto path{COMET_CTSTRING_VIEW("party.cscene")};
  const auto baseline{entities.GetEntityCount()};
  const auto& instance{scenes.GetSceneInstance()};
  CheckHandlerOrder(*this);
  REQUIRE(entities.GetEntityCount() == baseline);
  REQUIRE((scenes.RegisterComponent<game::Player, PlayerHandler>()));
  CHECK_FALSE((scenes.RegisterComponent<game::Player, PlayerHandler>()));
  CHECK_FALSE(scenes.LoadSceneResource(path));
  CHECK(instance.GetState() == scene::SceneInstanceState::Empty);
  CHECK_FALSE(entities.HasPendingStructuralChanges());

  // Reject the child before either entity is created.
  StatsHandler::minimum_health = 100;
  StatsHandler::allow_attachment = false;
  REQUIRE((scenes.RegisterComponent<game::Stats, StatsHandler>()));
  CHECK_FALSE(scenes.LoadSceneResource(path));
  CHECK(instance.GetState() == scene::SceneInstanceState::Empty);
  CHECK_FALSE(entities.HasPendingStructuralChanges());

  // A failed attachment rolls back the previously attached table.
  StatsHandler::minimum_health = 1;
  CHECK_FALSE(scenes.LoadSceneResource(path));
  REQUIRE(instance.GetState() == scene::SceneInstanceState::Loading);
  Advance();
  REQUIRE(instance.GetState() == scene::SceneInstanceState::Unloading);
  Advance();
  REQUIRE(instance.GetState() == scene::SceneInstanceState::Empty);
  REQUIRE(entities.GetEntityCount() == baseline);

  // Another owner having Stats cannot satisfy Player's same-owner rule.
  StatsHandler::allow_attachment = true;
  CHECK_FALSE(scenes.LoadSceneResource(COMET_CTSTRING_VIEW("missing.cscene")));
  REQUIRE(instance.GetState() == scene::SceneInstanceState::Empty);
  CHECK_FALSE(entities.HasPendingStructuralChanges());
  CHECK(entities.GetEntityCount() == baseline);

  // A valid scene envelope can still contain a truncated or overlong row.
  memory::SystemAllocator allocator{};
  SceneResource malformed{};
  malformed.id = GetRaw(
      GenerateResourceIdFromPath<SceneResource>(
          COMET_CTSTRING_VIEW("malformed.cscene")));
  malformed.type_id = SceneResource::kResourceTypeId;
  malformed.entities = Array<SceneResourceEntity>{&allocator};
  malformed.entities.EmplaceLast().id = {0, 1};
  malformed.components = Array<SceneComponentTable>{&allocator};
  auto& table{malformed.components.EmplaceLast()};
  constexpr auto name{PrismResource<game::Stats>::kResourceTypeName};
  table.type_name = Array<u8>::FromData(
      &allocator, reinterpret_cast<const u8*>(name.data()), name.size());
  table.entity_indices = Array<u32>{&allocator};
  table.entity_indices.PushLast(u32{0});
  table.data = Array<u8>{&allocator};
  table.data.PushLast(u8{42});
  const auto file_path{resource::internal::GenerateResourceAbsPath(
      COMET_CTSTRING_VIEW("resources"), malformed.id)};
  for (const usize size : {1u, 3u}) {
    table.data.Resize(size);
    REQUIRE(
        SaveResourceFile(file_path, PackSceneResource(malformed, &allocator)));
    CHECK_FALSE(scenes.LoadSceneResource(malformed.GetId()));
    REQUIRE(instance.GetState() == scene::SceneInstanceState::Empty);
    CHECK_FALSE(entities.HasPendingStructuralChanges());
  }

  // Reject the whole scene before publication if its game data exceeds budget.
  REQUIRE(scenes.SetComponentReadLimits({.storage = 0}));
  CHECK_FALSE(scenes.LoadSceneResource(path));
  REQUIRE(instance.GetState() == scene::SceneInstanceState::Empty);
  CHECK_FALSE(entities.HasPendingStructuralChanges());
  REQUIRE(scenes.SetComponentReadLimits({}));

  // Prepared game tables survive an update, including nested array values.
  REQUIRE(scenes.PrepareSceneResource(path));
  Advance();
  REQUIRE(scenes.HasPreparedScene());
  CHECK_FALSE(entities.HasPendingStructuralChanges());
  REQUIRE(scenes.PublishPreparedScene());
  Advance();
  REQUIRE(instance.GetState() == scene::SceneInstanceState::Loaded);
  CHECK_FALSE(scenes.SetComponentReadLimits({}));
  const auto root{instance.GetEntity({0, 2})};
  const auto child{instance.GetEntity({0, 3})};
  REQUIRE(entities.GetComponent<PlayerTag>(root));
  REQUIRE(entities.GetComponent<game::Stats>(root));
  REQUIRE(entities.GetComponent<game::Stats>(child));
  CHECK(entities.GetComponent<game::Stats>(root)->health == 100);
  CHECK(entities.GetComponent<game::Stats>(child)->health == 75);
  REQUIRE(scenes.UnloadSceneResource());
  Advance();
  CHECK(instance.GetState() == scene::SceneInstanceState::Empty);
  CHECK(entities.GetEntityCount() == baseline);
}
}  // namespace
