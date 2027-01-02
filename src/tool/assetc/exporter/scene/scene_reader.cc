// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "exporter/scene/scene_reader.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <optional>
#include <utility>

#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/logger/logger.h"
#include "comet/core/reflection/reflection.h"
#include "comet/core/type_trait.h"
#include "comet/data/asset/asset_ref.h"
#include "comet/data/scene/scene_entity_id.h"
#include "exporter/scene/scene_components.h"
#include "exporter/scene/scene_keys.h"
#include "json_field.h"
#include "prism/validation.h"

namespace comet {
namespace tool {
namespace assetc {
using Json = nlohmann::json;

bool ReadSceneEntityId(const Json& value, scene::SceneEntityId& id) {
  if (!value.is_string()) return false;
  const auto& str{value.get_ref<const Json::string_t&>()};
  return scene::TryParseSceneEntityId(str.data(), str.size(), id);
}

namespace {
constexpr schar kReaderLabel[]{"SceneExporter::ReadDocument"};

struct BuiltInReader {
  const Json& value;
  scene::SceneEntityId owner;
  memory::Allocator* allocator;
  AssetReferences* inputs;
  std::string& error;

  template <typename Data, typename Target, typename FlagBits>
  bool Decode(
      const Json& field, Data& data,
      const reflection::Property<Data, AssetRef<Target>, FlagBits>& property)
      const {
    // Nested prefab validation has no dependency sink. Track only the
    // effective paths after applying overrides to the expanded scene.
    if (inputs) {
      std::optional<asset::AssetType> target{};
      if constexpr (!AssetRef<Target>::kIsUnrestricted) {
        target = AssetRef<Target>::GetAssetType();
      }
      if (!inputs->Track(field, target, error)) {
        error = std::string{GetBuiltInComponentName<Data>()} +
                "." +
                property.GetAuthoredName() +
                ": " +
                error;
        return false;
      }
    }
    return ReadJsonField(field, (data.*property.member).path, allocator);
  }

  template <typename Data, typename T, typename FlagBits>
  bool Decode(
      const Json& field, Data& data,
      const reflection::Property<Data, T, FlagBits>& property) const {
    auto& out{data.*property.member};

    if constexpr (is_same_v<T, TString>) {
      return ReadJsonField(field, out, allocator);
    } else if constexpr (is_same_v<T, scene::SceneEntityId>) {
      return ReadSceneEntityId(field, out);
    } else if constexpr (is_same_v<T, scene::SceneLoopMode>) {
      bool loop{false};
      if (!ReadJsonField(field, loop)) return false;
      out = loop ? T::Loop : T::Once;
      return true;
    } else if constexpr (PrismFlags<FlagBits>) {
      return ReadJsonFlags<FlagBits>(field, out);
    } else if constexpr (is_enum_v<T>) {
      return field.is_string() &&
             TryParsePrismEnum(field.get_ref<const Json::string_t&>(), out);
    } else {
      return ReadJsonField(field, out);
    }
  }

  template <typename Entry>
  bool Read(Array<Entry>& table) const {
    if (!value.is_object()) {
      error = "expected a component object";
      return false;
    }

    Entry entry{};
    entry.entity_id = owner;
    usize matched{0};
    const bool valid{reflection::CheckAllProperties<decltype(entry.data)>(
        [&](const auto& property) {
          const auto* key{property.GetAuthoredName()};
          const auto it{value.find(key)};
          if (it == value.end()) {
            if (!property.authoring.is_required) return true;
            error = std::string{"missing field "} + key;
            return false;
          }

          if (!Decode(*it, entry.data, property)) {
            if (error.empty()) error = std::string{"invalid field "} + key;
            return false;
          }
          ++matched;
          return true;
        })};
    if (!valid) return false;
    if (matched != value.size()) {
      error = "unknown component field";
      return false;
    }

    // Evaluate conditional presence once all sibling values are available.
    const auto has_key{
        [this](const schar* key) { return value.contains(key); }};
    if constexpr (requires {
                    ValidatePrismPresence(
                        entry.data, has_key, prism::ValidationContext{});
                  }) {
      prism::ValidationDiagnostic diagnostic{};
      if (!ValidatePrismPresence(
              entry.data, has_key,
              prism::ValidationContext{nullptr, &diagnostic})) {
        schar reason[512]{};
        diagnostic.violation.Format(reason, sizeof(reason));
        error = std::string{diagnostic.GetProperty()} + ": " + reason;
        return false;
      }
    }

    table.PushLast(std::move(entry));
    return true;
  }
};

// SceneDocument also contains its header and the entity list. Only component
// tables have rows with an owner and a reflected payload.
template <typename Visit>
constexpr bool VisitBuiltIns(Visit visit) {
  return reflection::CheckAllProperties<scene::SceneDocument>(
      [&](const auto& property) {
        using Table = typename remove_cvref_t<decltype(property)>::Value;
        if constexpr (requires(Table& table) {
                        table[0].entity_id;
                        table[0].data;
                      }) {
          using Data = decltype(std::declval<Table&>()[0].data);
          constexpr resource::ResourceTypeName name{
              GetBuiltInComponentName<Data>()};
          return visit(name, property.member);
        }
        return true;
      });
}

static_assert(
    VisitBuiltIns([](auto name, auto) {
      usize matches{0};
      return VisitBuiltIns([&](auto other, auto) {
        if (other == name) ++matches;
        return matches <= 1;
      });
    }),
    "Duplicate built-in scene component name");

bool ReadComponent(
    const std::string& name, Json& value, scene::SceneEntityId owner,
    scene::SceneDocument& document, memory::Allocator* allocator,
    AssetReferences* inputs, SceneComponents& custom, std::string& error) {
  const BuiltInReader reader{value, owner, allocator, inputs, error};
  bool decoded{false};
  const bool unmatched{VisitBuiltIns([&](auto key, auto member) {
    if (key != name) return true;
    decoded = reader.Read(document.*member);
    return false;
  })};
  // A malformed built-in must never fall through to a game reader.
  if (unmatched) return custom.Read(owner, name, value, inputs, error);
  return decoded;
}
}  // namespace

bool RemapComponentReferences(
    Json& components, const SceneComponents& custom,
    const EntityReferenceVisitor& remap) {
  // The field type identifies an entity link. UUID-looking strings and
  // runtime ECS handles are unrelated and must retain their original values.
  const bool valid{VisitBuiltIns([&](auto key, auto member) {
    using Data =
        decltype((std::declval<scene::SceneDocument&>().*member)[0].data);
    return reflection::CheckAllProperties<Data>([&](const auto& property) {
      using T = typename remove_cvref_t<decltype(property)>::Value;
      if constexpr (is_same_v<T, scene::SceneEntityId>) {
        const auto component{components.find(key)};
        if (component == components.end()) return true;
        const auto field{component->find(property.GetAuthoredName())};
        return field == component->end() || remap(*field);
      }
      return true;
    });
  })};
  return valid && custom.Remap(components, remap);
}

bool ReadSceneDocument(
    CTStringView path, Json& value, scene::SceneDocument& document,
    memory::Allocator* allocator, AssetReferences* inputs,
    SceneComponents& custom) {
  // The expander has already checked the envelope and bounded the rows.
  if (value.contains(scene_key::kDocumentName) &&
      !ReadJsonField(
          value[scene_key::kDocumentName], document.name, allocator)) {
    return false;
  }

  document.entities.Reserve(value[scene_key::kEntities].size());
  for (auto& raw : value[scene_key::kEntities]) {
    if (!HasOnlyJsonKeys(
            raw, {scene_key::kId, scene_key::kParent, scene_key::kEntityName,
                  scene_key::kComponents}) ||
        !raw.contains(scene_key::kId)) {
      return false;
    }

    scene::SceneEntity entity{};
    if (!ReadSceneEntityId(raw[scene_key::kId], entity.id)) return false;
    if (raw.contains(scene_key::kParent) &&
        !raw[scene_key::kParent].is_null() &&
        !ReadSceneEntityId(raw[scene_key::kParent], entity.parent_id)) {
      return false;
    }

    if (raw.contains(scene_key::kEntityName) &&
        !ReadJsonField(raw[scene_key::kEntityName], entity.name, allocator)) {
      return false;
    }

    if (raw.contains(scene_key::kComponents)) {
      auto& components{raw[scene_key::kComponents]};
      if (!components.is_object()) return false;
      for (auto& [name, component] : components.items()) {
        std::string error{};
        if (!ReadComponent(
                name, component, entity.id, document, allocator, inputs, custom,
                error)) {
          COMET_LOG_ERROR(
              LoggerType::External, kReaderLabel, "invalid component",
              "asset_path", path, "component", name.c_str(), "entity_id",
              entity.id, "error",
              error.empty() ? "unknown component or invalid value"
                            : error.c_str());
          return false;
        }
      }
    }
    document.entities.PushLast(std::move(entity));
  }

  return custom.ValidateReferences(document);
}

bool ReportSceneValidationError(
    CTStringView path, const scene::SceneValidationFailure& failure,
    const prism::ValidationDiagnostic& diagnostic) {
  if (diagnostic.violation.rule != prism::ValidationRule::None) {
    schar reason[prism::kValidationMessageCapacity]{};
    diagnostic.violation.Format(reason, sizeof(reason));
    COMET_LOG_ERROR(
        LoggerType::External, kReaderLabel, "scene validation failed",
        "asset_path", path, "entity_id", failure.entity_id, "property",
        diagnostic.GetPath().data(), "error", reason);
    return false;
  }
  COMET_LOG_ERROR(
      LoggerType::External, kReaderLabel, "scene validation failed",
      "asset_path", path, "entity_id", failure.entity_id, "error",
      failure.GetMessage());
  return false;
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
