// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "exporter/scene/prefab_expander.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <map>
#include <set>
#include <utility>
#include <vector>

#include "nlohmann/json.hpp"
#include "picosha2.h"
////////////////////////////////////////////////////////////////////////////////

#include "asset_utils.h"
#include "comet/core/hash/hash.h"
#include "comet/core/id/id128.h"
#include "comet/data/scene/scene_entity_id.h"
#include "exporter/scene/scene_components.h"
#include "exporter/scene/scene_keys.h"
#include "exporter/scene/scene_reader.h"
#include "json_field.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
using Json = nlohmann::json;
using EntityKey = Json::string_t;
using EntityIndices = std::map<EntityKey, usize>;
using EntityIdMap = std::map<EntityKey, EntityKey>;
using SchemaPaths = std::set<Json::string_t>;

EntityKey FormatEntityKey(Id128 id) {
  schar buffer[kId128BufferLength]{};
  const auto length{FormatId128(id, buffer, sizeof(buffer))};
  return {buffer, length};
}

bool ReadEntityKey(const Json& value, EntityKey& key) {
  scene::SceneEntityId id{scene::kInvalidSceneEntityId};
  if (!ReadSceneEntityId(value, id)) return false;
  key = FormatEntityKey(scene::ToId128(id));
  return true;
}

// The root keeps the instance ID. Other IDs are the first 128 bits of a
// domain-separated SHA-256 of canonical instance and local IDs. No path,
// traversal index or display name enters the derivation.
EntityKey DeriveEntityKey(const EntityKey& instance, const EntityKey& local) {
  constexpr schar kIdDomain[]{"comet.prefab.v1:"};
  const auto input{kIdDomain + instance + ":" + local};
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
  constexpr schar kPrefabSuffix[]{".cprefab"};
  return path.ends_with(kPrefabSuffix) && IsRelativeAssetPath(path);
}

// Expand one authoring file, recursively. Each prefab is a closed,
// single-root hierarchy. Instances may parent to other entities in their
// containing document, but prefab internals may not reference external IDs.
class PrefabExpander {
 public:
  PrefabExpander(
      const TString& root, const ExporterRegistry& exporters,
      memory::Allocator* allocator, Json& dependencies)
      : root_{root},
        exporters_{exporters},
        allocator_{allocator},
        dependencies_{dependencies} {}

  bool Expand(
      CTStringView path, bool is_prefab, Json& result,
      SceneComponents* custom = nullptr) {
    constexpr usize kMaxPrefabDepth{64};
    const auto canonical{GetCanonicalPath(path)};
    if (!IsPathWithin(canonical, root_) ||
        stack_.size() >= kMaxPrefabDepth ||
        !IsFile(canonical))
      return Fail("invalid prefab path or nesting depth", path);
    for (const auto& active : stack_)
      if (active == canonical) return Fail("prefab dependency cycle", path);
    stack_.push_back(canonical);
    Json input{};
    const bool valid{
        ReadJsonAsset(canonical, allocator_, input) &&
        ExpandDocument(input, result) &&
        (!is_prefab || ValidatePrefab(result, custom))};
    stack_.pop_back();
    if (!valid) return Fail("invalid scene or prefab source", path);
    return true;
  }

 private:
  bool Fail(const schar* message, CTStringView path) const {
    COMET_LOG_ERROR(
        LoggerType::External, "PrefabExpander", message, "asset_path", path);
    return false;
  }

  bool ExpandDocument(const Json& input, Json& result) {
    SchemaPaths schemas{};
    if (!ReadHeader(input, schemas)) return false;

    result = Json::object();
    result[scene_key::kVersion] = input[scene_key::kVersion];
    if (input.contains(scene_key::kDocumentName)) {
      result[scene_key::kDocumentName] = input[scene_key::kDocumentName];
    }

    auto& entities{result[scene_key::kEntities]};
    entities = Json::array();
    std::set<EntityKey> ids{};
    for (const auto& entry : input[scene_key::kEntities]) {
      if (!entry.is_object() || !entry.contains(scene_key::kId)) return false;
      if (entry.contains(scene_key::kPrefab)) {
        Json expanded{};
        if (!ExpandInstance(entry, expanded, schemas) ||
            expanded.size() > resource::kMaxSceneEntityCount - entities.size())
          return false;
        for (auto& entity : expanded)
          if (!AppendEntity(std::move(entity), ids, entities)) return false;
      } else {
        if (!AppendEntity(entry, ids, entities)) return false;
      }
    }
    result[scene_key::kSchemas] = schemas;
    return true;
  }

  static bool ReadHeader(const Json& input, SchemaPaths& schemas) {
    if (!HasOnlyJsonKeys(
            input, {scene_key::kVersion, scene_key::kDocumentName,
                    scene_key::kEntities, scene_key::kSchemas}) ||
        !input.contains(scene_key::kVersion) ||
        !input[scene_key::kVersion].is_number_unsigned() ||
        input[scene_key::kVersion] != scene::kSceneDocumentVersion ||
        !input.contains(scene_key::kEntities) ||
        !input[scene_key::kEntities].is_array() ||
        input[scene_key::kEntities].size() > resource::kMaxSceneEntityCount) {
      return false;
    }
    if (input.contains(scene_key::kSchemas)) {
      if (!input[scene_key::kSchemas].is_array()) return false;
      for (const auto& schema : input[scene_key::kSchemas])
        if (!schema.is_string() ||
            !schemas.insert(schema.get<Json::string_t>()).second)
          return false;
    }
    return true;
  }

  bool ValidatePrefab(Json& result, SceneComponents* custom) const {
    const auto& entities{result[scene_key::kEntities]};
    usize roots{0};
    for (const auto& entity : entities) {
      if (!entity.contains(scene_key::kParent) ||
          entity[scene_key::kParent].is_null())
        ++roots;
    }
    if (roots != 1) return Fail("expected one prefab root", stack_.back());

    // The top-level document is validated by the cooker. Nested templates
    // must also be validated before an override can hide malformed fields.
    if (!custom) return true;
    auto doc{scene::GenerateSceneDocument(allocator_)};
    Json metadata{};
    if (!custom->Load(
            exporters_, root_, result[scene_key::kSchemas], allocator_,
            metadata) ||
        !ReadSceneDocument(
            stack_.back(), result, doc, allocator_, nullptr, *custom))
      return false;
    prism::ValidationDiagnostic diagnostic{};
    const auto validation{
        scene::ValidateSceneDocument(doc, allocator_, &diagnostic)};
    if (validation.HasError()) {
      return ReportSceneValidationError(
          stack_.back(), validation.GetError(), diagnostic);
    }
    return true;
  }

  bool AppendEntity(Json entity, std::set<EntityKey>& ids, Json& entities) {
    EntityKey key{};
    if (entities.size() >= resource::kMaxSceneEntityCount ||
        !ReadEntityKey(entity[scene_key::kId], key) ||
        !ids.insert(key).second)
      return false;
    entity[scene_key::kId] = key;
    entities.push_back(std::move(entity));
    return true;
  }

  bool ExpandInstance(const Json& entry, Json& entities, SchemaPaths& schemas) {
    if (!HasOnlyJsonKeys(
            entry, {scene_key::kId, scene_key::kPrefab, scene_key::kParent,
                    scene_key::kEntityName, scene_key::kOverrides,
                    scene_key::kEntityIds}) ||
        !entry[scene_key::kPrefab].is_string()) {
      return false;
    }
    EntityKey instance{};
    if (!ReadEntityKey(entry[scene_key::kId], instance)) return false;
    const auto& asset{entry[scene_key::kPrefab].get_ref<const EntityKey&>()};
    if (!IsPrefabPath(asset)) return false;
    const auto file{TrackAssetInput(root_, asset, dependencies_)};
    if (file.IsEmpty()) return false;
    Json document{};
    SceneComponents custom{};
    if (!Expand(file, true, document, &custom)) return false;
    for (const auto& schema : document[scene_key::kSchemas])
      schemas.insert(schema.get<Json::string_t>());
    entities = std::move(document[scene_key::kEntities]);

    EntityIndices indices{};
    EntityKey root_id{};
    for (usize i{0}; i < entities.size(); ++i) {
      const auto& entity{entities[i]};
      const auto key{entity[scene_key::kId].get<EntityKey>()};
      indices.emplace(key, i);
      if (!entity.contains(scene_key::kParent) ||
          entity[scene_key::kParent].is_null())
        root_id = key;
    }
    if (root_id.empty()) return false;

    if (entry.contains(scene_key::kOverrides) &&
        !ApplyOverrides(entry[scene_key::kOverrides], indices, entities)) {
      return false;
    }

    EntityIdMap remap{};
    if (!GenerateInstanceIds(entry, indices, root_id, instance, remap)) {
      return false;
    }
    return RemapEntities(entry, root_id, remap, entities, custom);
  }

  // Only existing components can be patched. The scene reader validates
  // the resulting fields once the instance has been expanded.
  static bool ApplyOverrides(
      const Json& overrides, const EntityIndices& indices, Json& entities) {
    if (!overrides.is_object()) return false;
    std::set<EntityKey> targets{};
    for (auto it{overrides.begin()}; it != overrides.end(); ++it) {
      EntityKey key{};
      if (!ReadEntityKey(Json(it.key()), key) || !targets.insert(key).second)
        return false;
      const auto target{indices.find(key)};
      if (target == indices.end() || !it.value().is_object()) return false;
      auto& entity{entities[target->second]};
      if (!entity.contains(scene_key::kComponents)) return false;
      auto& components{entity[scene_key::kComponents]};
      for (auto patch{it.value().begin()}; patch != it.value().end(); ++patch) {
        if (!components.contains(patch.key()) || !patch.value().is_object())
          return false;
        auto& component{components[patch.key()]};
        for (auto field{patch.value().begin()}; field != patch.value().end();
             ++field)
          component[field.key()] = field.value();
      }
    }
    return true;
  }

  static bool GenerateInstanceIds(
      const Json& entry, const EntityIndices& indices, const EntityKey& root_id,
      const EntityKey& instance, EntityIdMap& remap) {
    // Optional explicit IDs support migrations and stable externally-authored
    // references to children. Root mapping is always the instance UUID.
    if (entry.contains(scene_key::kEntityIds)) {
      const auto& explicit_ids{entry[scene_key::kEntityIds]};
      if (!explicit_ids.is_object()) return false;
      for (auto it{explicit_ids.begin()}; it != explicit_ids.end(); ++it) {
        EntityKey from{};
        EntityKey to{};
        if (!ReadEntityKey(Json(it.key()), from) ||
            !ReadEntityKey(it.value(), to) ||
            !indices.contains(from) ||
            from == root_id ||
            !remap.emplace(from, to).second)
          return false;
      }
    }
    for (const auto& [key, index] : indices) {
      (void)index;
      if (!remap.contains(key))
        remap.emplace(
            key, key == root_id ? instance : DeriveEntityKey(instance, key));
    }

    return true;
  }

  static bool RemapEntities(
      const Json& entry, const EntityKey& root_id, const EntityIdMap& remap,
      Json& entities, const SceneComponents& custom) {
    const EntityReferenceVisitor remap_reference{[&remap](Json& reference) {
      EntityKey key{};
      if (!ReadEntityKey(reference, key)) return false;
      const auto mapped{remap.find(key)};
      if (mapped == remap.end()) return false;
      reference = mapped->second;
      return true;
    }};

    for (auto& entity : entities) {
      const auto local{entity[scene_key::kId].get<EntityKey>()};
      entity[scene_key::kId] = remap.at(local);
      if (local == root_id) {
        if (entry.contains(scene_key::kParent)) {
          entity[scene_key::kParent] = entry[scene_key::kParent];
        }
        if (entry.contains(scene_key::kEntityName)) {
          entity[scene_key::kEntityName] = entry[scene_key::kEntityName];
        }
      } else if (!remap_reference(entity[scene_key::kParent])) {
        return false;
      }
      if (entity.contains(scene_key::kComponents) &&
          !RemapComponentReferences(
              entity[scene_key::kComponents], custom, remap_reference))
        return false;
    }
    return true;
  }

  const TString& root_;
  const ExporterRegistry& exporters_;
  memory::Allocator* allocator_;
  Json& dependencies_;
  std::vector<TString> stack_{};
};
}  // namespace

bool ExpandPrefabs(
    CTStringView path, const TString& root, bool is_prefab,
    const ExporterRegistry& exporters, memory::Allocator* allocator,
    Json& dependencies, Json& document) {
  dependencies = Json::object();
  PrefabExpander expander{root, exporters, allocator, dependencies};
  return expander.Expand(path, is_prefab, document);
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
