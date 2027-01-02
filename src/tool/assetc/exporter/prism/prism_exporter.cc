// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "exporter/prism/prism_exporter.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <string>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "asset.h"
#include "asset_utils.h"
#include "comet/data/resource/prism/prism_resource.h"
#include "exporter/exporter_registry.h"
#include "exporter/prism/comet_bindings.h"
#include "exporter/prism/prism_references.h"
#include "prism/schema/json.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
using Json = nlohmann::json;
}  // namespace

bool PrismExporter::InputsMatch(const TString& root, const Json& metadata) {
  // Refresh older cooks once. Their stamps can omit typed references.
  // Both sets are present even when a document has no references.
  return metadata.contains(kAssetInputsKey) &&
         metadata.contains(kAssetInputTypesKey) &&
         AssetInputsMatch(root, metadata, kPrismSchemasKey);
}

bool PrismExporter::LoadSchemas(
    const ExporterRegistry& exporters, const TString& root,
    const Json& paths, memory::Allocator* allocator,
    prism::schema::Registry& registry, ReferenceSchema& references,
    Json& metadata, std::string& error) {
  auto& stamps{metadata[kPrismSchemasKey]};
  if (!paths.is_array()) {
    error = "expected a schemas array";
    return false;
  }

  constexpr usize kMaxSchemaBytes{64 * 1024 * 1024};
  usize remaining{kMaxSchemaBytes};
  stamps = Json::object();
  if (paths.empty()) return true;
  Array<Array<schar>> buffers{allocator};
  std::vector<prism::schema::Source> sources{};
  for (const auto& entry : paths) {
    if (!entry.is_string()) {
      error = "expected a schema path";
      return false;
    }
    const auto& path{entry.get_ref<const std::string&>()};
    if (!path.ends_with(".schema.json") || stamps.contains(path)) {
      error = "invalid or repeated schema path: " + path;
      return false;
    }

    const auto file{TrackAssetInput(root, path, stamps)};
    auto& bytes{buffers.EmplaceLast(allocator)};
    if (file.IsEmpty() || !ReadAssetSource(file, remaining, bytes)) {
      error = "cannot read schema within asset root: " + path;
      return false;
    }
    remaining -= bytes.GetSize();
    sources.push_back({path, {bytes.GetData(), bytes.GetSize()}});
  }
  if (!registry.Load(sources, error)) return false;
  TrackCodecs(exporters.GetBindings(), registry, metadata);
  return references.Build(registry, exporters.GetBindings().codec, error);
}

bool PrismExporter::EncodeValue(
    const prism::schema::ValueCodec& codec, const prism::schema::Type& type,
    const Json& source, std::vector<u8>& payload, std::string& error) {
  prism::schema::Value value{};
  if (!prism::schema::ParseJsonValue(codec, type, source, value, error))
    return false;
  return codec.Serialize(type, value, payload, error);
}

namespace {
bool PackValue(
    ResourceFilesContext& context, const std::string& name,
    const std::vector<u8>& payload) {
  // Keep game types separate from built-in resource names.
  const auto tag{resource::kPrismResourcePrefix + name};
  const auto type{COMET_STRING_ID(tag.c_str())};
  const auto id{HashCombine(
      COMET_STRING_ID(context.asset_descr.asset_path.GetCTStr()), type)};
  auto file{resource::internal::PackPrismRecord(
      id, type, name, payload.size(), context.allocator,
      [&](serialization::BinaryWriter& writer) {
        return payload.empty() ||
               writer.WriteBytes(payload.data(), payload.size());
      })};
  if (file.resource_id == resource::kInvalidRawResourceId) return false;

  context.files.PushLast(std::move(file));
  return true;
}

struct RecordSource {
  Json document{};
  prism::schema::Registry registry{};
  ReferenceSchema references{};
  const prism::schema::Type* type{nullptr};

  bool Load(
      CTStringView path, const TString& root, ResourceFilesContext& context,
      Json& metadata, std::string& error) {
    if (!IsPathWithin(path, root) ||
        !ReadJsonAsset(path, context.allocator, document) ||
        !document.is_object() ||
        document.size() != 3 ||
        !document.contains("schemas") ||
        document["schemas"].empty() ||
        !document.contains("type") ||
        !document["type"].is_string() ||
        !document.contains("value")) {
      error = "expected a .cdata object containing schemas, type and value";
      return false;
    }

    if (!PrismExporter::LoadSchemas(
            context.exporters, root, document["schemas"], context.allocator,
            registry, references, metadata, error)) {
      return false;
    }

    const auto& name{document["type"].get_ref<const std::string&>()};
    type = registry.FindType(name);
    if (!type || type->kind != prism::schema::Kind::Structure) {
      error = "unknown or non-structure root type: " + name;
      return false;
    }
    return true;
  }
};

bool Cook(
    const TString& root, ResourceFilesContext& context, std::string& error) {
  auto& asset{context.asset_descr};
  const auto path{GetCanonicalPath(asset.asset_abs_path)};
  RecordSource record{};
  if (!record.Load(path, root, context, asset.metadata, error)) return false;

  AssetReferences inputs{root, context};
  const auto& type{*record.type};
  auto& value{record.document["value"]};
  if (!record.references.Visit(type, value, &inputs, {}, error)) return false;

  const auto& codec{context.exporters.GetBindings().codec};
  std::vector<u8> payload{};
  if (!PrismExporter::EncodeValue(codec, type, value, payload, error)) {
    return false;
  }
  const auto& name{type.name};
  if (!PackValue(context, name, payload)) {
    error = "could not pack Prism resource";
    return false;
  }

  asset.metadata["prism_type"] = name;
  return true;
}
}  // namespace

bool PrismExporter::InspectRecord(
    CTStringView path, const TString& root, ResourceFilesContext& context,
    std::string& name, std::string& error) {
  RecordSource record{};
  Json metadata{};
  if (!record.Load(path, root, context, metadata, error)) return false;

  // A referenced record may use a different schema set than its consumer.
  // Keep the stamps separately from the consumer's declaration registry.
  auto& schemas{context.asset_descr.metadata[kPrismSchemasKey]};
  for (const auto& [key, stamp] : metadata[kPrismSchemasKey].items()) {
    const auto found{schemas.find(key)};
    if (found != schemas.end() && *found != stamp) {
      error = "schema changed during inspection: " + key;
      return false;
    }
    schemas[key] = stamp;
  }
  name = record.type->name;
  return true;
}

bool PrismExporter::AreInputsCurrent(const nlohmann::json& metadata) const {
  const auto& root{GetRootAssetPath()};
  return InputsMatch(root, metadata) && !metadata[kPrismSchemasKey].empty();
}

void PrismExporter::PopulateFiles(ResourceFilesContext& context) const {
  std::string error{};
  if (!Cook(GetRootAssetPath(), context, error)) {
    COMET_LOG_ERROR(
        LoggerType::External, "PrismExporter::PopulateFiles",
        "could not cook data asset", "asset_path",
        context.asset_descr.asset_abs_path, "error", error.c_str());
  }
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
