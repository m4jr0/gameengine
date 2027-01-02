// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_PRISM_PRISM_REFERENCES_H_
#define COMET_TOOL_ASSETC_EXPORTER_PRISM_PRISM_REFERENCES_H_

// External. ///////////////////////////////////////////////////////////////////
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "nlohmann/json_fwd.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/string/tstring.h"
#include "comet/data/asset/asset_type.h"
#include "prism/schema/value.h"

namespace comet {
namespace tool {
namespace assetc {
struct ResourceFilesContext;
class AssetExporter;
class ExporterRegistry;

inline constexpr schar kAssetReferenceKey[]{"asset.ref"};
using EntityReferenceVisitor = std::function<bool(nlohmann::json&)>;

// The path borrows the authored string during the visit. Any has no
// concrete target. A record argument describes the expected source only.
struct TypedAssetReference {
  const std::string& path;
  std::optional<asset::AssetType> target{};
};

// One dependency set per source, shared by built-in and game records.
class AssetReferences {
 public:
  AssetReferences(const TString& root, ResourceFilesContext& context);
  [[nodiscard]] static bool AreTypesCurrent(
      const ExporterRegistry& exporters, const nlohmann::json& metadata);

  [[nodiscard]] bool Track(
      const nlohmann::json& path, const schar* kind, std::string& error);

  [[nodiscard]] bool Track(
      const TypedAssetReference& reference, std::string& error);

 private:
  [[nodiscard]] bool Inspect(
      const std::string& path, nlohmann::json& identity, std::string& error);

  ResourceFilesContext& context_;
  const TString& root_;
  // A dependency stamp alone says nothing about the requested kind.
  std::map<std::string, const AssetExporter*> checked_kinds_{};
  nlohmann::json& inputs_;
  nlohmann::json& types_;
};

// Compile the shape of each field once per schema set. The registry owns
// the declarations and must outlive the plan and all its visits.
class ReferenceSchema {
 public:
  [[nodiscard]] bool Build(
      const prism::schema::Registry& registry,
      const ExporterRegistry& exporters, std::string& error);

  // Prefab remapping supplies only the entity visitor. The final expanded
  // document supplies the asset sink after all overrides have been applied.
  [[nodiscard]] bool Visit(
      const prism::schema::Type& type, nlohmann::json& source,
      AssetReferences* assets, const EntityReferenceVisitor& visit_entity,
      std::string& error) const;

 private:
  enum class Kind : u8 { Value, Record, Entity, LegacyPath, Asset };
  struct Field {
    const prism::schema::Property* property{nullptr};
    const prism::schema::Type* element{nullptr};
    usize dimensions{0};
    Kind kind{Kind::Value};
    const schar* exporter_kind{nullptr};
    std::optional<asset::AssetType> target{};
  };

  struct Visitor;
  [[nodiscard]] static bool Describe(
      const prism::schema::Property& property,
      const ExporterRegistry& exporters, Field& field, std::string& error);

  const prism::schema::ValueCodec* codec_{nullptr};
  std::map<const prism::schema::Type*, std::vector<Field>> records_{};
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_PRISM_PRISM_REFERENCES_H_
