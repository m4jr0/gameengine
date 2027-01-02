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
#include <future>
#include <sstream>

#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "prism/compiler.h"
#include "prism/generator/schema_generator.h"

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

constexpr asset::AssetType kWeapon{
    "game.Weapon", asset::AssetTypeKind::PrismRecord};

class WeaponExporter final : public AssetExporter {
 public:
  static constexpr std::string_view kReferenceKind{"weapon"};
  static constexpr CTStringView kExtensions[]{
      COMET_TCHAR("weapon"), COMET_TCHAR("disabled")};

  static constexpr AssetTypes DescribeAssetTypes(CTStringView) {
    return {.source = kWeapon};
  }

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

struct UnqualifiedType : DialogueExporter {
  static constexpr AssetTypes DescribeAssetTypes(CTStringView) {
    return {.source = {"Dialogue"}};
  }
};

struct AmbiguousSource : DialogueExporter {
  static constexpr AssetTypes DescribeAssetTypes(CTStringView) {
    return {.source = kWeapon, .source_from_record = true};
  }
};

struct DuplicateSubasset : DialogueExporter {
  static constexpr asset::AssetType kItems[]{asset::kMesh, asset::kMesh};

  static constexpr AssetTypes DescribeAssetTypes(CTStringView) {
    return {.source = kWeapon, .subassets = kItems};
  }
};

// Query through the public exporter API during a cook. Inspect the captured
// results after the workers and exporter instances have been torn down.
struct TypeProbe : AssetExporter {
  static constexpr CTStringView kExtensions[]{COMET_TCHAR("probe")};
  inline static AssetTypes model{};
  inline static AssetTypes texture{};
  inline static AssetTypes shader{};
  inline static AssetTypes module{};
  inline static AssetTypes scene{};
  inline static AssetTypes prefab{};
  inline static AssetTypes data{};
  inline static AssetTypes weapon{};
  inline static AssetTypes disabled{};
  inline static AssetTypes sidecar{};
  inline static AssetTypes undeclared{};

  void PopulateFiles(ResourceFilesContext& context) const override {
    model = context.GetAssetTypes(COMET_TCHAR("models/eve.FBX"));
    texture = context.GetAssetTypes(COMET_TCHAR("brick.png"));
    shader = context.GetAssetTypes(COMET_TCHAR("pbr.cshader"));
    module = context.GetAssetTypes(COMET_TCHAR("pbr.vk.vert"));
    scene = context.GetAssetTypes(COMET_TCHAR("arena.cscene"));
    prefab = context.GetAssetTypes(COMET_TCHAR("tower.cprefab"));
    data = context.GetAssetTypes(COMET_TCHAR("item.cdata"));
    weapon = context.GetAssetTypes(COMET_TCHAR("rifle.weapon"));
    disabled = context.GetAssetTypes(COMET_TCHAR("ignored.disabled"));
    sidecar = context.GetAssetTypes(COMET_TCHAR("damage.txt"));
    undeclared = context.GetAssetTypes(COMET_TCHAR("self.probe"));
    context.source_only = true;
  }
};
}  // namespace

TEST_CASE("Exporter registration rejects conflicts atomically", "[assetc]") {
  Compiler compiler{};
  REQUIRE(compiler.RegisterExporter<WeaponExporter>());
  CHECK_FALSE(compiler.RegisterExporter<WeaponExporter>());
  CHECK_FALSE(compiler.RegisterExporter<DuplicateKind>());
  CHECK_FALSE(compiler.RegisterExporter<OverlappingExtensions>());
  CHECK_FALSE(compiler.RegisterExporter<DuplicateExtension>());
  CHECK_FALSE(compiler.RegisterExporter<BuiltinConflict>());
  CHECK_FALSE(compiler.RegisterExporter<ReservedExtension>());
  CHECK_FALSE(compiler.RegisterExporter<InvalidExtension>());
  CHECK_FALSE(compiler.RegisterExporter<UnqualifiedType>());
  CHECK_FALSE(compiler.RegisterExporter<AmbiguousSource>());
  CHECK_FALSE(compiler.RegisterExporter<DuplicateSubasset>());
  CHECK(compiler.RegisterExporter<DialogueExporter>());
  CHECK(WeaponExporter::instances == 0);
}

TEST_CASE(
    "Source compatibility distinguishes records and subassets", "[assetc]") {
  namespace fs = std::filesystem;
  REQUIRE(fs::is_regular_file("input assets/test.vk.vert"));
  fs::create_directories("type-assets");
  std::ofstream{"type-assets/test.probe"} << "probe";

  Compiler compiler{};
  REQUIRE(compiler.RegisterExporter<WeaponExporter>());
  REQUIRE(compiler.RegisterExporter<TypeProbe>());
  REQUIRE(compiler.Compile({
      .asset_path = "type-assets",
      .resource_path = "type-resources",
      .metadata_path = "type-metadata",
      .force = true,
  }));

  using Probe = TypeProbe;
  using enum AssetCompatibility;
  CHECK(Probe::model.HasSource());
  CHECK(Probe::model.CheckSource(asset::kModel) == Compatible);
  CHECK(Probe::model.CheckSource(asset::kTexture) == Incompatible);
  CHECK_FALSE(Probe::model.CanContain(asset::kTexture));
  for (const auto type :
       {asset::kMesh, asset::kSkeleton, asset::kAnimationClip,
        asset::kMaterial}) {
    CAPTURE(type.name);
    CHECK(Probe::model.CanContain(type));
    CHECK(Probe::model.CheckSource(type) == Incompatible);
  }

  CHECK(Probe::texture.CheckSource(asset::kTexture) == Compatible);
  CHECK(Probe::shader.CheckSource(asset::kShader) == Compatible);
  CHECK(Probe::module.CheckSource(asset::kShaderModule) == Compatible);
  CHECK(Probe::scene.CheckSource(asset::kScene) == Compatible);
  CHECK(Probe::prefab.CheckSource(asset::kPrefab) == Compatible);
  CHECK(Probe::prefab.CheckSource(asset::kScene) == Incompatible);
  CHECK_FALSE(Probe::disabled.HasSource());
  CHECK_FALSE(Probe::sidecar.HasSource());
  CHECK_FALSE(Probe::undeclared.HasSource());

  CHECK(Probe::weapon.CheckSource(kWeapon) == Compatible);
  CHECK(Probe::weapon.CheckSource({"game.Weapon"}) == Incompatible);
  CHECK(Probe::data.HasSource());
  CHECK(Probe::data.CheckSource(asset::kModel) == Incompatible);
  CHECK(Probe::data.CheckSource(kWeapon) == NeedsInspection);

  prism::schema::Type root{};
  root.name = "game.Weapon";
  CHECK(Probe::data.MatchesRecord(kWeapon, root));
  root.name = "game.WeaponStats";
  CHECK_FALSE(Probe::data.MatchesRecord(kWeapon, root));
  root.name = "game.Weapon";
  root.kind = prism::schema::Kind::Enum;
  CHECK_FALSE(Probe::data.MatchesRecord(kWeapon, root));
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

namespace {
namespace schema = prism::schema;

// Scores fit in one byte despite the logical u16. Wire zero is reserved.
struct ScoreCodec {
  static constexpr auto kName{"game.Score"};
  static constexpr auto kLayout{prism::PrimitiveType::kU16};
  static constexpr u64 kRevision{1};

  static std::uint64_t GetScore(const schema::Value& value) {
    return std::get<std::uint64_t>(std::get<prism::PrimitiveValue>(value.data));
  }

  static bool Validate(const schema::Value& value, std::string& error) {
    if (GetScore(value) <= 100) return true;
    error = "score exceeds 100";
    return false;
  }

  static bool Encode(
      const schema::Value& value, schema::CodecWriter& writer, std::string&) {
    const u8 score{static_cast<u8>(GetScore(value) + 1)};
    writer.Write({&score, 1});
    return true;
  }

  static bool Decode(
      schema::CodecReader& reader, schema::Value& value, std::string& error) {
    const auto score{reader.Read(1).front()};
    if (score == 0) {
      error = "reserved score";
      return false;
    }
    value.data = prism::PrimitiveValue{static_cast<std::uint64_t>(score - 1)};
    return true;
  }
};

struct RevisedScoreCodec : ScoreCodec {
  static constexpr u64 kRevision{2};
};

void RegisterLayouts(Compiler& compiler) {
  REQUIRE(compiler.RegisterLayout("game.PlayerName", schema::Container::Utf8));
  REQUIRE(compiler.RegisterLayout("game.List", schema::Container::Array));
}

std::string GenerateScoresSchema() {
  const auto result{prism::Compile(R"(
    namespace game;
    @sized extern type PlayerName;
    @sized extern type List<T>;
    extern type Score;
    struct Entry {
      @max_length(4) property PlayerName name;
      property Score score;
    }
    @meta("scene.component")
    struct Scores {
      @max_length_bytes(13) property List<Entry> players;
    }
  )")};
  REQUIRE(result.Succeeded());
  std::ostringstream stream{};
  std::string error{};
  REQUIRE(prism::SchemaGenerator{}.Generate(result.model, {}, stream, error));
  return stream.str();
}
}  // namespace

TEST_CASE("Native registrations are local to a compiler", "[assetc][codec]") {
  Compiler compiler{};
  RegisterLayouts(compiler);
  REQUIRE_FALSE(
      compiler.RegisterLayout("comet.TString", schema::Container::Utf8));
  REQUIRE_FALSE(compiler.RegisterLayout("game.", schema::Container::Utf8));
  REQUIRE_FALSE(compiler.RegisterCodec(
      ScoreCodec::kName,
      {.layout = ScoreCodec::kLayout, .encode = ScoreCodec::Encode}, 1));
  REQUIRE(compiler.RegisterCodec<ScoreCodec>());
  REQUIRE_FALSE(compiler.RegisterCodec<ScoreCodec>());
  REQUIRE_FALSE(compiler.RegisterLayout("game.Score", schema::Container::Utf8));

  schema::Registry registry{};
  const auto json{GenerateScoresSchema()};
  const schema::Source sources[]{{"scores", json}};
  std::string error{};
  REQUIRE(registry.Load(sources, error));
  REQUIRE(registry.FindType("game.Scores") != nullptr);
  const auto& type{*registry.FindType("game.Scores")};
  const auto& codec{compiler.GetValueCodec()};
  schema::Value value{};
  constexpr auto kPlayers{R"({"players":[{"name":"Alex","score":42}]})"};
  REQUIRE(codec.Parse(type, kPlayers, value, error));
  std::vector<u8> bytes{};
  REQUIRE(codec.Serialize(type, value, bytes, error));
  REQUIRE(bytes.size() == 21);
  CHECK(bytes.back() == 43);
  schema::Value decoded{};
  REQUIRE(codec.Deserialize(type, bytes, decoded, error));
  CHECK(decoded == value);

  // Element bytes include each name prefix and the compressed score.
  // Two empty names already exceed the 13-byte limit.
  CHECK_FALSE(codec.Parse(type, R"({"players":[{},{}]})", decoded, error));
  CHECK(error.find("game.Scores.players:") != std::string::npos);

  // Share a read-only configuration, keeping traversal state per call.
  const auto round_trip{[&]() {
    schema::Value result{};
    std::vector<u8> output{};
    std::string message{};
    return codec.Deserialize(type, bytes, result, message) &&
           codec.Serialize(type, result, output, message) &&
           output == bytes;
  }};
  auto worker{std::async(std::launch::async, round_trip)};
  CHECK(round_trip());
  CHECK(worker.get());

  Compiler other{};
  RegisterLayouts(other);
  CHECK_FALSE(other.GetValueCodec().Parse(type, kPlayers, decoded, error));
  CHECK(error == "game.Scores.players[0].score: missing layout for game.Score");
  CHECK_FALSE(
      codec.Parse(type, R"({"players":[{"score":101}]})", decoded, error));
  CHECK(error.find("players[0].score") != std::string::npos);
  CHECK(error.find("score exceeds 100") != std::string::npos);

  auto limited{codec};
  limited.max_bytes = bytes.size() - 1;
  std::vector<u8> output{77};
  CHECK_FALSE(limited.Serialize(type, value, output, error));
  CHECK(
      error.find("players[0].score: byte limit exceeded") != std::string::npos);
  REQUIRE(output.size() == 1);
  CHECK(output.front() == 77);

  limited = codec;
  limited.max_values = 4;
  CHECK_FALSE(limited.Deserialize(type, bytes, decoded, error));
  CHECK(error.find("value limit exceeded") != std::string::npos);
  limited = codec;
  limited.max_depth = 2;
  CHECK_FALSE(limited.Deserialize(type, bytes, decoded, error));
  CHECK(error.find("depth limit exceeded") != std::string::npos);

  bytes.back() = 0;
  CHECK_FALSE(codec.Deserialize(type, bytes, decoded, error));
  CHECK(error.find("reserved score") != std::string::npos);
  bytes.back() = 102;
  CHECK_FALSE(codec.Deserialize(type, bytes, decoded, error));
  CHECK(error.find("score exceeds 100") != std::string::npos);
  bytes.pop_back();
  CHECK_FALSE(codec.Deserialize(type, bytes, decoded, error));
  CHECK(error.find("truncated native value") != std::string::npos);
  CHECK(decoded == value);
}

TEST_CASE(
    "Game codecs participate in scene and data cooking", "[assetc][codec]") {
  namespace fs = std::filesystem;
  REQUIRE(fs::is_regular_file("input assets/test.vk.vert"));
  fs::create_directories("scores");
  std::ofstream{"scores/scores.schema.json"} << GenerateScoresSchema();
  std::ofstream{"scores/high.cdata"} << R"({
    "type":"game.Scores","schemas":["scores.schema.json"],
    "value":{"players":[{"name":"Alex","score":42}]}
  })";
  std::ofstream{"scores/level.cscene"} << R"({
    "version":1,"schemas":["scores.schema.json"],
    "entities":[{"id":"00000000-0000-0000-0000-000000000001",
      "components":{"game.Scores":{"players":[{"name":"Alex","score":42}]}}}]
  })";

  CompilerOptions options{
      .asset_path = "scores",
      .resource_path = "scores-resources",
      .metadata_path = "scores-metadata",
      .force = true,
  };
  Compiler compiler{};
  RegisterLayouts(compiler);
  REQUIRE(compiler.RegisterCodec<ScoreCodec>());
  REQUIRE(compiler.Compile(options));
  CHECK_FALSE(compiler.RegisterLayout("game.Other", schema::Container::Utf8));
  constexpr auto kData{"scores-metadata/high.cdata.meta"};
  constexpr auto kScene{"scores-metadata/level.cscene.meta"};
  const auto previous{fs::last_write_time(kData) - std::chrono::seconds{10}};
  fs::last_write_time(kData, previous);
  fs::last_write_time(kScene, previous);

  options.force = false;
  REQUIRE(compiler.Compile(options));
  CHECK(fs::last_write_time(kData) == previous);
  CHECK(fs::last_write_time(kScene) == previous);

  Compiler unrelated{};
  RegisterLayouts(unrelated);
  REQUIRE(unrelated.RegisterCodec<ScoreCodec>());
  REQUIRE(unrelated.RegisterLayout("game.Unused", schema::Container::Utf8));
  REQUIRE(unrelated.Compile(options));
  CHECK(fs::last_write_time(kData) == previous);

  Compiler revised{};
  RegisterLayouts(revised);
  REQUIRE(revised.RegisterCodec<RevisedScoreCodec>());
  REQUIRE(revised.Compile(options));
  CHECK(fs::last_write_time(kData) != previous);
  CHECK(fs::last_write_time(kScene) != previous);

  // A changed layout must run validation even with unchanged source files.
  Compiler narrower{};
  REQUIRE(narrower.RegisterLayout("game.PlayerName", schema::BoundedUtf8{3}));
  REQUIRE(narrower.RegisterLayout("game.List", schema::Container::Array));
  REQUIRE(narrower.RegisterCodec<RevisedScoreCodec>());
  const auto cooked{fs::last_write_time(kData)};
  CHECK_FALSE(narrower.Compile(options));
  CHECK(fs::last_write_time(kData) == cooked);

  Compiler missing{};
  RegisterLayouts(missing);
  CHECK_FALSE(missing.Compile(options));
  CHECK(fs::last_write_time(kData) == cooked);
}

TEST_CASE(
    "Game hooks bracket each cook, including failed exports", "[assetc]") {
  namespace fs = std::filesystem;
  REQUIRE(fs::is_regular_file("input assets/test.vk.vert"));
  fs::create_directories("hook-assets");
  std::ofstream{"hook-assets/broken.cdata"} << "{}";

  struct State {
    int starts{0};
    int stops{0};
    bool ready{false};
  } state{};

  Compiler compiler{};
  CompilerOptions options{
      .asset_path = "hook-assets",
      .resource_path = "hook-resources",
      .metadata_path = "hook-metadata",
      .hooks = {
          .user_data = &state,
          .initialize =
              [](memory::Allocator&, void* data) noexcept {
                auto& current{*static_cast<State*>(data)};
                ++current.starts;
                return current.ready;
              },
          .shutdown =
              [](void* data) noexcept { ++static_cast<State*>(data)->stops; },
      }};
  const char* help[]{"game_assetc", "--help"};
  const char* invalid[]{"game_assetc", "--unknown"};
  CHECK(compiler.Run(2, help, options) == 0);
  CHECK(compiler.Run(2, invalid, options) != 0);
  CHECK(state.starts == 0);

  CHECK_FALSE(compiler.Compile(options));
  CHECK(state.starts == 1);
  CHECK(state.stops == 0);

  state.ready = true;
  CHECK_FALSE(compiler.Compile(options));
  CHECK(state.starts == 2);
  CHECK(state.stops == 1);

  REQUIRE(fs::remove("hook-assets/broken.cdata"));
  CHECK(compiler.Compile(options));
  CHECK(state.starts == 3);
  CHECK(state.stops == 2);
}

TEST_CASE(
    "A game hook cannot start a second cook on the shared scheduler",
    "[assetc]") {
  namespace fs = std::filesystem;
  using namespace comet::tool::assetc;

  REQUIRE(fs::is_regular_file("input assets/test.vk.vert"));
  fs::create_directories("nested-assets");
  struct State {
    Compiler nested{};
    CompilerOptions options{
        .asset_path = "nested-assets", .resource_path = "nested-resources"};
    bool attempted{false};
    bool succeeded{false};
  } state{};

  Compiler outer{};
  CompilerOptions options{
      .asset_path = "input assets",
      .resource_path = "resources",
      .metadata_path = "metadata",
      .hooks = {
          .user_data = &state,
          .initialize = [](memory::Allocator&, void* data) noexcept {
            auto& current{*static_cast<State*>(data)};
            current.attempted = true;
            current.succeeded = current.nested.Compile(current.options);
            return true;
          },
      }};
  REQUIRE(outer.Compile(options));
  REQUIRE(state.attempted);
  CHECK_FALSE(state.succeeded);

  // The rejected cook never started. Its registrations are still open.
  REQUIRE(state.nested.RegisterExporter<WeaponExporter>());
  REQUIRE(state.nested.Compile(state.options));
  CHECK(fs::is_regular_file("nested-assets/library.meta"));
}

namespace {
// Each line names either an input consumed by this export or a stored path.
struct RecipeExporter final : AssetExporter {
  static constexpr CTStringView kExtensions[]{COMET_TCHAR("recipe")};

  void PopulateFiles(ResourceFilesContext& context) const override {
    std::ifstream input{
        std::filesystem::path{context.asset_descr.asset_abs_path.GetCTStr()}};
    std::string usage{};
    std::string path{};
    while (input >> usage >> path) {
      const auto kind{
          usage == "read" ? DependencyKind::Content
                          : DependencyKind::Reference};
      if (context.TrackDependency(path, kind).IsEmpty()) return;
    }
    context.source_only = input.eof();
  }
};
}  // namespace

TEST_CASE(
    "Only content edges propagate export changes and reject cycles",
    "[assetc][dependencies]") {
  namespace fs = std::filesystem;
  REQUIRE(fs::is_regular_file("input assets/test.vk.vert"));
  const CompilerOptions options{
      .asset_path = "recipes",
      .resource_path = "recipe-resources",
      .metadata_path = "recipe-metadata",
  };
  fs::remove_all("recipes");
  fs::remove_all("recipe-metadata");
  fs::create_directories("recipes");
  const auto write{[](const char* name, const char* text) {
    const auto path{fs::path{"recipes"} / name};
    const auto stamp{
        fs::exists(path) ? fs::last_write_time(path)
                         : fs::file_time_type::clock::now()};
    std::ofstream{path} << text;
    fs::last_write_time(path, stamp - std::chrono::seconds{5});
  }};
  const auto version{[](const char* name) {
    std::ifstream stream{
        fs::path{"recipe-metadata"} / (std::string{name} + ".meta")};
    const auto metadata = nlohmann::json::parse(stream);
    return metadata.at("asset_version").get<u64>();
  }};

  // A diamond shares one leaf. The back reference is a legal path-only cycle.
  write("base.recipe", "read left.recipe\nread right.recipe");
  write("left.recipe", "read leaf.recipe\nstore leaf.recipe");
  write("right.recipe", "store leaf.recipe\nread leaf.recipe");
  write("preview.recipe", "store leaf.recipe");
  write("leaf.recipe", "read balance.txt\nstore base.recipe");
  write("balance.txt", "10");
  Compiler compiler{};
  REQUIRE(compiler.RegisterExporter<RecipeExporter>());
  REQUIRE(compiler.Compile(options));
  REQUIRE(compiler.Compile(options));
  CHECK(version("base.recipe") == 1);

  write("balance.txt", "20");
  REQUIRE(compiler.Compile(options));
  CHECK(version("leaf.recipe") == 2);
  CHECK(version("left.recipe") == 2);
  CHECK(version("right.recipe") == 2);
  CHECK(version("base.recipe") == 2);
  CHECK(version("preview.recipe") == 1);

  // Simulate an interrupted cook that published only the leaf.
  const auto leaf{fs::path{"recipe-metadata/leaf.recipe.meta"}};
  auto prior = nlohmann::json::parse(std::ifstream{leaf});
  prior["asset_version"] = 3;
  std::ofstream{leaf} << prior;
  REQUIRE(compiler.Compile(options));
  CHECK(version("leaf.recipe") == 3);
  CHECK(version("base.recipe") == 3);
  CHECK(version("preview.recipe") == 1);

  write("leaf.recipe", "read base.recipe");
  CHECK_FALSE(compiler.Compile(options));
  CHECK(version("leaf.recipe") == 3);
  CHECK(version("base.recipe") == 3);

  // Recover without forcing a cook. Dropped edges must stay gone.
  write("leaf.recipe", "store base.recipe");
  REQUIRE(compiler.Compile(options));
  CHECK(version("base.recipe") == 4);
  // A path-only user sees both edits of the leaf's own source, even
  // when the first edit caused an unrelated content cycle.
  CHECK(version("preview.recipe") == 3);
  REQUIRE(fs::remove("recipes/balance.txt"));
  REQUIRE(compiler.Compile(options));
  CHECK(version("base.recipe") == 4);

  write("base.recipe", "read base.recipe");
  CHECK_FALSE(compiler.Compile(options));
  CHECK(version("base.recipe") == 4);
}
