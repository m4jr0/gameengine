// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "exporter/scene/scene_exporter.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <cmath>
#include <map>
#include <set>
#include <vector>
#include "assimp/Importer.hpp"
#include "nlohmann/json.hpp"
#include "picosha2.h"
////////////////////////////////////////////////////////////////////////////////

#include "asset_utils.h"
#include "comet/core/hash/hash.h"
#include "comet/core/id/id128.h"
#include "comet/core/string/unicode.h"
#include "comet/data/resource/model/mesh_subasset_id.h"
#include "comet/data/scene/scene_entity_id.h"
#include "exporter/assimp_utils.h"
#include "exporter/model/mesh_identity.h"
#include "exporter/scene/scene_components.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
using Json = nlohmann::json;

bool HasOnlyKeys(const Json& value,
                 std::initializer_list<const schar*> keys) {
  if (!value.is_object()) return false;
  for (auto it{value.begin()}; it != value.end(); ++it) {
    bool found{false};
    for (const auto* key : keys) {
      if (it.key() == key) {
        found = true;
        break;
      }
    }
    if (!found) return false;
  }
  return true;
}

bool ReadId(const Json& value, scene::SceneEntityId& id) {
  if (!value.is_string()) return false;
  const auto& str{value.get_ref<const Json::string_t&>()};
  return scene::TryParseSceneEntityId(str.data(), str.size(), id);
}

bool ReadString(const Json& value, TString& str, memory::Allocator* allocator) {
  if (!value.is_string()) return false;
  const auto& raw{value.get_ref<const Json::string_t&>()};
  if (raw.find('\0') != Json::string_t::npos) return false;
  str = TString::WithAllocator(allocator);
#ifdef COMET_WIDE_TCHAR
  str.Resize(raw.size());
  usize written{0};
  for (usize offset{0}; offset < raw.size();) {
    u32 code{0};
    if (!unicode::DecodeUtf8(reinterpret_cast<const u8*>(raw.data()),
                             raw.size(), offset, code)) return false;
    written += unicode::EncodeWide(code, str.GetTStr() + written);
  }
  str.Resize(written);
#else
  str.Append(raw.data(), raw.size());
#endif
  return true;
}

bool ReadFloats(const Json& value, f32* out, usize count) {
  if (!value.is_array() || value.size() != count) return false;
  for (usize i{0}; i < count; ++i) {
    if (!value[i].is_number()) return false;
    out[i] = value[i].get<f32>();
  }
  return true;
}

bool ReadTransform(const Json& value, scene::SceneTransform& transform) {
  if (!HasOnlyKeys(value, {"position", "rotation", "scale"})) return false;
  f32 values[4]{};
  if (value.contains("position")) {
    if (!ReadFloats(value["position"], values, 3)) return false;
    transform.position = math::Vec3{values[0], values[1], values[2]};
  }
  if (value.contains("rotation")) {
    if (!ReadFloats(value["rotation"], values, 4)) return false;
    // JSON rotation uses the quaternion constructor order: w, x, y, z.
    transform.rotation = math::Quat{values[0], values[1], values[2], values[3]};
  }
  if (value.contains("scale")) {
    if (!ReadFloats(value["scale"], values, 3)) return false;
    transform.scale = math::Vec3{values[0], values[1], values[2]};
  }
  return true;
}


bool ReadFloat(const Json& value, const schar* key, f32& out) {
  if (!value.contains(key)) return true;
  if (!value[key].is_number()) return false;
  out = value[key].get<f32>();
  return true;
}

bool ReadBool(const Json& value, const schar* key, bool& out) {
  if (!value.contains(key)) return true;
  if (!value[key].is_boolean()) return false;
  out = value[key].get<bool>();
  return true;
}

bool ReadLight(const Json& value, scene::SceneLight& light) {
  if (!HasOnlyKeys(value, {"type", "color", "intensity", "range",
      "inner_angle", "outer_angle", "shadows", "shadow_max_distance",
      "shadow_bias_constant", "shadow_bias_slope", "cascade_count",
      "cascade_lambda"})) return false;
  if (value.contains("type")) {
    if (value["type"] == "directional") light.type = 1;
    else if (value["type"] == "spot") light.type = 2;
    else if (value["type"] == "point") light.type = 3;
    else return false;
  }
  if (value.contains("color")) {
    f32 color[3]{};
    if (!ReadFloats(value["color"], color, 3)) return false;
    light.color = {color[0], color[1], color[2]};
  }
  if (value.contains("cascade_count")) {
    if (!value["cascade_count"].is_number_unsigned() ||
        value["cascade_count"] > kU32Max) return false;
    light.cascade_count = value["cascade_count"].get<u32>();
  }
  return ReadFloat(value, "intensity", light.intensity) &&
      ReadFloat(value, "range", light.range) &&
      ReadFloat(value, "inner_angle", light.inner_angle) &&
      ReadFloat(value, "outer_angle", light.outer_angle) &&
      ReadBool(value, "shadows", light.shadows) &&
      ReadFloat(value, "shadow_max_distance", light.shadow_max_distance) &&
      ReadFloat(value, "shadow_bias_constant", light.shadow_bias_constant) &&
      ReadFloat(value, "shadow_bias_slope", light.shadow_bias_slope) &&
      ReadFloat(value, "cascade_lambda", light.cascade_lambda);
}

bool ReadCamera(const Json& value, scene::SceneCamera& camera) {
  return HasOnlyKeys(value, {"fov", "near_plane", "far_plane", "main"}) &&
      ReadFloat(value, "fov", camera.fov) &&
      ReadFloat(value, "near_plane", camera.near_plane) &&
      ReadFloat(value, "far_plane", camera.far_plane) &&
      ReadBool(value, "main", camera.is_main);
}

bool ReadComponent(
    const std::string& name, const Json& value, scene::SceneEntityId owner,
    scene::SceneDocument& document, memory::Allocator* allocator,
    std::set<Json::string_t>& mesh_assets, SceneComponents& custom,
    std::string& error) {
  if (name == "comet.scene.Transform") {
    scene::SceneTransformEntry entry{};
    entry.entity_id = owner;
    if (!ReadTransform(value, entry.data)) return false;
    document.transforms.PushLast(std::move(entry));
    return true;
  }
  if (name == "comet.scene.StaticModel") {
    const auto& model{value};
    scene::SceneStaticModelEntry entry{};
    entry.entity_id = owner;
    if (!HasOnlyKeys(model, {"asset"}) ||
        !model.contains("asset") ||
        !ReadString(model["asset"], entry.data.asset_path, allocator))
      return false;
    mesh_assets.insert(model["asset"].get<Json::string_t>());
    document.static_models.PushLast(std::move(entry));
    return true;
  }
  if (name == "comet.scene.Mesh") {
    const auto& mesh{value};
    scene::SceneMeshEntry entry{};
    entry.entity_id = owner;
    if (!HasOnlyKeys(mesh, {"asset", "mesh_id"}) ||
        !mesh.contains("asset") ||
        !mesh.contains("mesh_id") ||
        !ReadString(mesh["asset"], entry.data.asset_path, allocator) ||
        !mesh["mesh_id"].is_number_unsigned() ||
        !resource::IsValidMeshSubassetId(mesh["mesh_id"].get<u64>()))
      return false;
    entry.data.mesh_id = mesh["mesh_id"].get<u32>();
    mesh_assets.insert(mesh["asset"].get<Json::string_t>());
    document.meshes.PushLast(std::move(entry));
    return true;
  }
  if (name == "comet.scene.Skeleton") {
    const auto& skeleton{value};
    scene::SceneSkeletonEntry entry{};
    entry.entity_id = owner;
    if (!HasOnlyKeys(skeleton, {"asset"}) ||
        !skeleton.contains("asset") ||
        !ReadString(skeleton["asset"], entry.data.asset_path, allocator))
      return false;
    mesh_assets.insert(skeleton["asset"].get<Json::string_t>());
    document.skeletons.PushLast(std::move(entry));
    return true;
  }
  if (name == "comet.scene.SkinnedMesh") {
    const auto& mesh{value};
    scene::SceneSkinnedMeshEntry entry{};
    entry.entity_id = owner;
    if (!HasOnlyKeys(mesh, {"asset", "mesh_id", "skeleton"}) ||
        !mesh.contains("asset") ||
        !mesh.contains("mesh_id") ||
        !mesh.contains("skeleton") ||
        !ReadString(mesh["asset"], entry.data.asset_path, allocator) ||
        !ReadId(mesh["skeleton"], entry.data.skeleton_entity_id) ||
        !mesh["mesh_id"].is_number_unsigned() ||
        !resource::IsValidMeshSubassetId(mesh["mesh_id"].get<u64>()))
      return false;
    entry.data.mesh_id = mesh["mesh_id"].get<u32>();
    mesh_assets.insert(mesh["asset"].get<Json::string_t>());
    document.skinned_meshes.PushLast(std::move(entry));
    return true;
  }
  if (name == "comet.scene.Animation") {
    const auto& anim{value};
    scene::SceneAnimationEntry entry{};
    entry.entity_id = owner;
    if (!HasOnlyKeys(anim, {"asset", "clip", "speed", "loop"}) ||
        !anim.contains("asset") ||
        !anim.contains("clip") ||
        !ReadString(anim["asset"], entry.data.asset_path, allocator) ||
        !ReadString(anim["clip"], entry.data.clip, allocator))
      return false;
    if (anim.contains("speed")) {
      if (!anim["speed"].is_number()) return false;
      entry.data.speed = anim["speed"].get<f32>();
    }
    if (anim.contains("loop")) {
      if (!anim["loop"].is_boolean()) return false;
      entry.data.loop_mode = anim["loop"].get<bool>() ? 2 : 1;
    }
    mesh_assets.insert(anim["asset"].get<Json::string_t>());
    document.animations.PushLast(std::move(entry));
    return true;
  }
  if (name == "comet.scene.Light") {
    scene::SceneLightEntry entry{};
    entry.entity_id = owner;
    if (!ReadLight(value, entry.data)) return false;
    document.lights.PushLast(std::move(entry));
    return true;
  }
  if (name == "comet.scene.Camera") {
    scene::SceneCameraEntry entry{};
    entry.entity_id = owner;
    if (!ReadCamera(value, entry.data)) return false;
    document.cameras.PushLast(std::move(entry));
    return true;
  }
  return resource::IsValidGameComponentName(name.data(), name.size()) &&
         custom.Read(owner, name, value, error);
}

bool ReadDocument(
    CTStringView path, const Json& value, scene::SceneDocument& document,
    memory::Allocator* allocator, std::set<Json::string_t>& mesh_assets,
    SceneComponents& custom) {
  // The expander has already checked the envelope and bounded the rows.
  if (value.contains("name") &&
      !ReadString(value["name"], document.name, allocator))
    return false;
  for (const auto& raw : value["entities"]) {
    if (!HasOnlyKeys(raw, {"id", "parent", "name", "components"}) ||
        !raw.contains("id"))
      return false;
    scene::SceneEntity entity{};
    if (!ReadId(raw["id"], entity.id)) return false;
    if (raw.contains("parent") &&
        !raw["parent"].is_null() &&
        !ReadId(raw["parent"], entity.parent_id))
      return false;
    if (raw.contains("name") &&
        !ReadString(raw["name"], entity.name, allocator))
      return false;
    if (raw.contains("components")) {
      const auto& components{raw["components"]};
      if (!components.is_object()) return false;
      for (const auto& [name, component] : components.items()) {
        std::string error{};
        if (!ReadComponent(
                name, component, entity.id, document, allocator, mesh_assets,
                custom, error)) {
          COMET_LOG_ERROR(
              LoggerType::External, "SceneExporter::ReadDocument",
              "invalid component", "asset_path", path, "component", name.c_str(),
              "entity_id", entity.id, "error",
              error.empty() ? "unknown component or invalid value" : error.c_str());
          return false;
        }
      }
    }
    document.entities.PushLast(std::move(entity));
  }

  return true;
}

bool ReportValidationError(
    CTStringView path, const scene::SceneValidationResult& result,
    const prism::ValidationDiagnostic& diagnostic) {
  if (diagnostic.violation.rule != prism::ValidationRule::None) {
    schar reason[192]{};
    diagnostic.violation.Format(reason, sizeof(reason));
    COMET_LOG_ERROR(
        LoggerType::External, "SceneExporter::ReadDocument",
        "scene validation failed", "asset_path", path, "entity_id",
        result.entity_id, "property", diagnostic.GetPath().data(), "error",
        reason);
    return false;
  }
  COMET_LOG_ERROR(LoggerType::External, "SceneExporter::ReadDocument",
                  "scene validation failed", "asset_path", path,
                  "entity_id", result.entity_id, "error", result.GetMessage());
  return false;
}

using EntityKey = Json::string_t;

EntityKey FormatEntityKey(Id128 id) {
  schar buffer[kId128BufferLength]{};
  const auto length{FormatId128(id, buffer, sizeof(buffer))};
  return {buffer, length};
}

bool ReadEntityKey(const Json& value, EntityKey& key) {
  scene::SceneEntityId id{scene::kInvalidSceneEntityId};
  if (!ReadId(value, id)) return false;
  key = FormatEntityKey(scene::ToId128(id));
  return true;
}

// The root keeps the instance ID. Other IDs are the first 128 bits of a
// domain-separated SHA-256 of canonical instance and local IDs. No path,
// traversal index or display name enters the derivation.
EntityKey DeriveEntityKey(const EntityKey& instance, const EntityKey& local) {
  const auto input{"comet.prefab.v1:" + instance + ":" + local};
  u8 digest[kSha256DigestSize]{};
  picosha2::hash256(input, digest, digest + kSha256DigestSize);

  // The first digest byte is the most significant byte on every host.
  Id128 id{};
  for (usize i{0}; i < sizeof(u64); ++i) {
    id.high = (id.high << 8) | digest[i];
    id.low = (id.low << 8) | digest[sizeof(u64) + i];
  }
  return FormatEntityKey(id);
}

bool IsPrefabPath(const EntityKey& path) {
  return path.ends_with(".cprefab") && IsRelativeAssetPath(path);
}

// Expand one authoring file, recursively. Each prefab is a closed,
// single-root hierarchy. Instances may parent to other entities in their
// containing document, but prefab internals may not reference external IDs.
class PrefabExpander {
 public:
  PrefabExpander(const TString& root, memory::Allocator* allocator,
                 Json& dependencies)
      : root_{root}, allocator_{allocator}, dependencies_{dependencies} {}

  bool Expand(CTStringView path, bool is_prefab, Json& result) {
    constexpr usize kMaxPrefabDepth{64};
    const auto canonical{GetCanonicalPath(path)};
    if (!IsPathWithin(canonical, root_) || stack_.size() >= kMaxPrefabDepth ||
        !IsFile(canonical)) return Fail("invalid prefab path or nesting depth", path);
    for (const auto& active : stack_)
      if (active == canonical) return Fail("prefab dependency cycle", path);
    stack_.push_back(canonical);
    Json input;
    bool valid{ReadJsonAsset(canonical, allocator_, input) &&
               ExpandDocument(input, is_prefab, result)};
    stack_.pop_back();
    if (!valid) return Fail("invalid scene or prefab source", path);
    return true;
  }

 private:
  bool Fail(const schar* message, CTStringView path) const {
    COMET_LOG_ERROR(LoggerType::External, "PrefabExpander", message,
                    "asset_path", path);
    return false;
  }

  bool ExpandDocument(const Json& input, bool is_prefab, Json& result) {
    if (!HasOnlyKeys(input, {"version", "name", "entities", "schemas"}) ||
        !input.contains("version") || !input["version"].is_number_unsigned() ||
        input["version"] != scene::kSceneDocumentVersion ||
        !input.contains("entities") || !input["entities"].is_array() ||
        input["entities"].size() > resource::kMaxSceneEntityCount) return false;
    std::set<EntityKey> schemas{};
    if (input.contains("schemas")) {
      if (!input["schemas"].is_array()) return false;
      for (const auto& schema : input["schemas"])
        if (!schema.is_string() || !schemas.insert(schema.get<EntityKey>()).second)
          return false;
    }
    result = Json::object();
    result["version"] = input["version"];
    if (input.contains("name")) result["name"] = input["name"];
    auto& entities{result["entities"]};
    entities = Json::array();
    std::set<EntityKey> ids{};
    for (const auto& entry : input["entities"]) {
      if (!entry.is_object() || !entry.contains("id")) return false;
      if (entry.contains("prefab")) {
        Json expanded;
        if (!ExpandInstance(entry, expanded, schemas) ||
            expanded.size() > resource::kMaxSceneEntityCount - entities.size())
          return false;
        for (auto& entity : expanded)
          if (!AppendEntity(std::move(entity), ids, entities)) return false;
      } else {
        if (!AppendEntity(entry, ids, entities)) return false;
      }
    }
    result["schemas"] = schemas;
    if (is_prefab) {
      usize roots{0};
      for (const auto& entity : entities) {
        if (!entity.contains("parent") || entity["parent"].is_null()) ++roots;
      }
      if (roots != 1) return Fail("expected one prefab root", stack_.back());

      // The top-level document is validated by the cooker. Nested templates
      // must also be validated before an override can hide malformed fields.
      if (stack_.size() == 1) return true;
      auto doc{scene::GenerateSceneDocument(allocator_)};
      std::set<EntityKey> unused{};
      SceneComponents custom{};
      Json metadata{};
      if (!custom.Load(root_, result["schemas"], allocator_, metadata) ||
          !ReadDocument(stack_.back(), result, doc, allocator_, unused, custom))
        return false;
      prism::ValidationDiagnostic diagnostic{};
      const auto validation{
          scene::ValidateSceneDocument(doc, allocator_, &diagnostic)};
      if (!validation.IsValid())
        return ReportValidationError(stack_.back(), validation, diagnostic);
    }
    return true;
  }

  bool AppendEntity(Json entity, std::set<EntityKey>& ids, Json& entities) {
    EntityKey key;
    if (entities.size() >= resource::kMaxSceneEntityCount ||
        !ReadEntityKey(entity["id"], key) || !ids.insert(key).second) return false;
    entity["id"] = key;
    entities.push_back(std::move(entity));
    return true;
  }

  bool ExpandInstance(
      const Json& entry, Json& entities, std::set<EntityKey>& schemas) {
    if (!HasOnlyKeys(entry, {"id", "prefab", "parent", "name",
                             "overrides", "entity_ids"}) ||
        !entry["prefab"].is_string()) return false;
    EntityKey instance;
    if (!ReadEntityKey(entry["id"], instance)) return false;
    const auto& asset{entry["prefab"].get_ref<const EntityKey&>()};
    if (!IsPrefabPath(asset)) return false;
    const auto file{TrackAssetInput(root_, asset, dependencies_)};
    if (file.IsEmpty()) return false;
    Json document;
    if (!Expand(file, true, document)) return false;
    for (const auto& schema : document["schemas"])
      schemas.insert(schema.get<EntityKey>());
    entities = std::move(document["entities"]);

    std::map<EntityKey, usize> indices{};
    EntityKey root_id;
    for (usize i{0}; i < entities.size(); ++i) {
      const auto& entity{entities[i]};
      const auto key{entity["id"].get<EntityKey>()};
      indices.emplace(key, i);
      if (!entity.contains("parent") || entity["parent"].is_null()) root_id = key;
    }
    if (root_id.empty()) return false;

    // Property overrides patch an existing component, not arbitrary objects,
    // arrays, hierarchy or identity. The normal typed readers validate every
    // resulting field including enum values, required fields and references.
    if (entry.contains("overrides")) {
      const auto& overrides{entry["overrides"]};
      if (!overrides.is_object()) return false;
      std::set<EntityKey> targets{};
      for (auto it{overrides.begin()}; it != overrides.end(); ++it) {
        EntityKey key;
        if (!ReadEntityKey(Json(it.key()), key) || !targets.insert(key).second)
          return false;
        const auto target{indices.find(key)};
        if (target == indices.end() || !it.value().is_object()) return false;
        auto& entity{entities[target->second]};
        if (!entity.contains("components")) return false;
        auto& components{entity["components"]};
        for (auto patch{it.value().begin()}; patch != it.value().end(); ++patch) {
          if (!components.contains(patch.key()) || !patch.value().is_object())
            return false;
          auto& component{components[patch.key()]};
          for (auto field{patch.value().begin()}; field != patch.value().end(); ++field)
            component[field.key()] = field.value();
        }
      }
    }

    // Optional explicit IDs support migrations and stable externally-authored
    // references to children. Root mapping is always the instance UUID.
    std::map<EntityKey, EntityKey> remap{};
    if (entry.contains("entity_ids")) {
      const auto& explicit_ids{entry["entity_ids"]};
      if (!explicit_ids.is_object()) return false;
      for (auto it{explicit_ids.begin()}; it != explicit_ids.end(); ++it) {
        EntityKey from, to;
        if (!ReadEntityKey(Json(it.key()), from) || !ReadEntityKey(it.value(), to) ||
            !indices.contains(from) || from == root_id ||
            !remap.emplace(from, to).second) return false;
      }
    }
    for (const auto& [key, index] : indices) {
      (void)index;
      if (!remap.contains(key))
        remap.emplace(key, key == root_id ? instance : DeriveEntityKey(instance, key));
    }

    auto remap_reference = [&](Json& reference) {
      EntityKey key;
      if (!ReadEntityKey(reference, key)) return false;
      const auto mapped{remap.find(key)};
      if (mapped == remap.end()) return false;
      reference = mapped->second;
      return true;
    };
    for (auto& entity : entities) {
      const auto local{entity["id"].get<EntityKey>()};
      entity["id"] = remap.at(local);
      if (local == root_id) {
        if (entry.contains("parent")) entity["parent"] = entry["parent"];
        if (entry.contains("name")) entity["name"] = entry["name"];
      } else if (!remap_reference(entity["parent"])) {
        return false;
      }
      if (entity.contains("components") &&
          entity["components"].contains("comet.scene.SkinnedMesh")) {
        auto& mesh{entity["components"]["comet.scene.SkinnedMesh"]};
        if (!remap_reference(mesh["skeleton"])) return false;
      }
    }
    return true;
  }

  const TString& root_;
  memory::Allocator* allocator_;
  Json& dependencies_;
  std::vector<TString> stack_{};
};

// The scene and model exporters run independently, so validate against the
// source instead of depending on the order in which cooked files are written.
using MeshCatalog = Map<u32, bool>;

bool LoadMeshCatalog(CTStringView path, CTStringView metadata_path,
                     memory::Allocator* allocator, MeshCatalog& catalog,
                     std::set<resource::RawResourceId>* clips = nullptr,
                     CTStringView asset_path = {}) {
  struct Params {
    CTStringView path;
    Assimp::Importer importer{};
    const aiScene* scene{nullptr};
  } params{path};
  job::CounterGuard guard{};
  job::Scheduler::Get().KickAndWait(job::GenerateIOJobDescr(
      [](job::IOJobParamsHandle handle) {
        auto& params{*static_cast<Params*>(handle)};
        const NarrowPathBuffer narrow_path{params.path};
        if (narrow_path.GetData() != nullptr) {
          params.scene = params.importer.ReadFile(narrow_path.GetData(),
                                                   kModelImportFlags);
        }
      }, &params, guard.GetCounter()));

  const auto* scene{params.scene};
  if (scene == nullptr || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE ||
      scene->mRootNode == nullptr) return false;
  // Do not author skinned geometry through the static mesh path, even if a
  // source has bones but no animation clips.
  bool has_bones{false};
  for (u32 i{0}; i < scene->mNumMeshes; ++i)
    has_bones |= scene->mMeshes[i]->HasBones();
  if (clips == nullptr ? (has_bones || scene->HasAnimations()) : !has_bones)
    return false;
  if (clips != nullptr) {
    // All authored meshes sharing a palette must agree on inverse bind
    // matrices for shared joints. The legacy format has one bind per joint.
    Map<stringid::StringId, math::Mat4> inverse_binds{allocator};
    for (u32 i{0}; i < scene->mNumMeshes; ++i) {
      const auto* mesh{scene->mMeshes[i]};
      for (u32 j{0}; j < mesh->mNumBones; ++j) {
        const auto* bone{mesh->mBones[j]};
        const auto id{COMET_STRING_ID(bone->mName.C_Str())};
        const auto inverse{ToMat4x4(bone->mOffsetMatrix)};
        const auto* previous{inverse_binds.TryGet(id)};
        if (previous == nullptr) {
          inverse_binds.Set(id, inverse);
          continue;
        }
        for (u32 column{0}; column < 4; ++column)
          for (u32 row{0}; row < 4; ++row)
            if (std::abs((*previous)[column][row] - inverse[column][row]) >
                0.0001f) return false;
      }
    }
    std::set<resource::RawResourceId> ambiguous{};
    for (u32 i{0}; i < scene->mNumAnimations; ++i) {
      const auto id{resource::GetRaw(animation::GenerateQualifiedAnimationClipId(
          asset_path, scene->mAnimations[i]->mName.C_Str()))};
      if (!clips->insert(id).second) ambiguous.insert(id);
    }
    for (const auto id : ambiguous) clips->erase(id);
  }

  auto metadata = GetMetadata(metadata_path);
  Array<u32> ids{allocator};
  if (!ResolveMeshIds(*scene, metadata, ids)) return false;
  catalog = MeshCatalog{allocator};
  Array<const aiNode*> stack{allocator};
  stack.PushLast(scene->mRootNode);
  while (!stack.IsEmpty()) {
    const auto* node{stack.TakeLast()};
    for (u32 i{0}; i < node->mNumMeshes; ++i) {
      const auto index{node->mMeshes[i]};
      if (index >= ids.GetSize()) return false;
      if (!clips || scene->mMeshes[index]->HasBones())
        catalog.Set(ids[index], true);
    }
    for (u32 i{0}; i < node->mNumChildren; ++i)
      stack.PushLast(node->mChildren[i]);
  }
  return true;
}

struct ModelInputs {
  const TString& root;
  const TString& metadata_root;
  memory::Allocator* allocator;

  [[nodiscard]] bool Load(
      const TString& path, MeshCatalog& meshes,
      std::set<resource::RawResourceId>* clips = nullptr) const {
    return LoadMeshCatalog(
        root / path, GenerateAssetMetadataFilePath(metadata_root / path),
        allocator, meshes, clips, path);
  }
};

bool ValidateStaticMeshes(
    const scene::SceneDocument& document, const ModelInputs& inputs) {
  Map<resource::StaticModelResourceId, MeshCatalog> catalogs{inputs.allocator};
  for (const auto& entry : document.meshes) {
    const auto& mesh{entry.data};
    const auto id{
        resource::GenerateResourceIdFromPath<resource::StaticModelResource>(
            mesh.asset_path)};
    const auto* catalog{catalogs.TryGet(id)};
    if (!catalog) {
      MeshCatalog loaded{inputs.allocator};
      if (!inputs.Load(mesh.asset_path, loaded)) return false;
      catalogs.Set(id, std::move(loaded));
      catalog = catalogs.TryGet(id);
    }
    if (!catalog || !catalog->TryGet(mesh.mesh_id)) {
      COMET_LOG_ERROR(
          LoggerType::External, "SceneExporter::ValidateStaticMeshes",
          "missing or unsupported static mesh subasset", "model_path",
          mesh.asset_path, "mesh_id", mesh.mesh_id);
      return false;
    }
  }
  return true;
}

bool ValidateRigReferences(
    const scene::SceneDocument& document, const ModelInputs& inputs) {
  struct SkinCatalog {
    MeshCatalog meshes{};
    std::set<resource::RawResourceId> clips{};
  };
  Map<resource::SkeletonResourceId, SkinCatalog> catalogs{inputs.allocator};
  const auto skeleton_id{[](const TString& path) {
    return resource::GenerateResourceIdFromPath<resource::SkeletonResource>(
        path);
  }};

  for (const auto& entry : document.skeletons) {
    const auto& path{entry.data.asset_path};
    const auto id{skeleton_id(path)};
    if (catalogs.TryGet(id)) continue;
    SkinCatalog catalog{};
    if (!inputs.Load(path, catalog.meshes, &catalog.clips)) return false;
    catalogs.Set(id, std::move(catalog));
  }
  for (const auto& entry : document.skinned_meshes) {
    const auto* catalog{catalogs.TryGet(skeleton_id(entry.data.asset_path))};
    if (!catalog || !catalog->meshes.TryGet(entry.data.mesh_id)) return false;
  }
  for (const auto& entry : document.animations) {
    const auto* catalog{catalogs.TryGet(skeleton_id(entry.data.asset_path))};
    if (!catalog) return false;
    auto qualified{TString::WithAllocator(inputs.allocator)};
    qualified.Append(entry.data.asset_path);
    qualified.Append(COMET_TCHAR("|"));
    qualified.Append(entry.data.clip);
    const auto clip{
        animation::GenerateAnimationClipId(CTStringView{qualified})};
    if (!catalog->clips.contains(resource::GetRaw(clip))) return false;
  }
  return true;
}

bool ReadScene(
    ResourceFilesContext& context, const TString& root, bool is_prefab,
    scene::SceneDocument& document, SceneComponents& custom,
    std::set<EntityKey>& paths) {
  auto& asset{context.asset_descr};
  auto& prefabs{asset.metadata[kCometEditorAssetMetadataKeyScenePrefabAssets]};
  prefabs = Json::object();
  PrefabExpander expander{root, context.allocator, prefabs};
  Json source{};
  if (!expander.Expand(asset.asset_abs_path, is_prefab, source)) return false;
  if (!custom.Load(root, source["schemas"], context.allocator, asset.metadata))
    return false;

  return ReadDocument(asset.asset_abs_path, source, document, context.allocator,
                      paths, custom);
}

bool TrackModelInputs(AssetDescr& asset, const TString& root,
                      const std::set<EntityKey>& paths) {
  // Check each unique source before opening any model catalogs. This also
  // covers whole-model entries which do not need a mesh lookup.
  auto& models{asset.metadata[kCometEditorAssetMetadataKeySceneMeshAssets]};
  models = Json::object();
  for (const auto& path : paths) {
    const auto file{TrackAssetInput(root, path, models)};
    if (file.IsEmpty() || !IsModelAssetExtension(GetExtension(file))) {
      COMET_LOG_ERROR(
          LoggerType::External, "SceneExporter::TrackModelInputs",
          "missing or unsupported model asset", "model_path", path.c_str());
      return false;
    }
  }
  return true;
}

bool CookScene(ResourceFilesContext& context, const ModelInputs& inputs) {
  auto& asset{context.asset_descr};
  const bool is_prefab{
      GetExtension(asset.asset_abs_path) == COMET_TCHAR("cprefab")};
  auto document{scene::GenerateSceneDocument(context.allocator)};
  SceneComponents custom{};
  std::set<EntityKey> paths{};
  if (!ReadScene(context, inputs.root, is_prefab, document, custom, paths))
    return false;

  resource::SceneResource cooked{};
  const auto id{resource::GenerateResourceIdFromPath<resource::SceneResource>(
      asset.asset_path)};
  scene::SceneValidationResult validation{};
  prism::ValidationDiagnostic diagnostic{};
  if (!resource::CookSceneResource(
          document, id, context.allocator, cooked, &validation, &diagnostic)) {
    if (!validation.IsValid())
      return ReportValidationError(
          asset.asset_abs_path, validation, diagnostic);
    return false;
  }

  if (!TrackModelInputs(asset, inputs.root, paths)) return false;
  if (!ValidateStaticMeshes(document, inputs)) return false;
  if (!ValidateRigReferences(document, inputs)) return false;

  asset.metadata[kCometEditorAssetMetadataKeySceneCompilerVersion] =
      kSceneSourceCompilerVersion;
  if (is_prefab) {
    context.source_only = true;
    return true;
  }
  custom.Cook(cooked, context.allocator);
  auto file{resource::PackSceneResource(cooked, context.allocator)};
  if (file.resource_id == resource::kInvalidRawResourceId) return false;
  context.files.PushLast(std::move(file));
  return true;
}
}  // namespace

bool SceneExporter::IsCompatible(CTStringView extension) const {
  return extension == COMET_TCHAR("cscene") ||
         extension == COMET_TCHAR("cprefab");
}

void SceneExporter::PopulateFiles(ResourceFilesContext& context) const {
  const auto root{GetCanonicalPath(GetRootAssetPath())};
  const ModelInputs inputs{root, root_metadata_path_, context.allocator};
  try {
    if (CookScene(context, inputs)) return;
    COMET_LOG_ERROR(
        LoggerType::External, "SceneExporter::PopulateFiles",
        "invalid scene asset", "asset_path",
        context.asset_descr.asset_abs_path);
  } catch (const Json::exception& error) {
    COMET_LOG_ERROR(
        LoggerType::External, "SceneExporter::PopulateFiles",
        "scene JSON processing failed", "asset_path",
        context.asset_descr.asset_abs_path, "error", error.what());
  }
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
