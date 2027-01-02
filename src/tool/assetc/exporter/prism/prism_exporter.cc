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
  // Prism records always persist the reference set, even when it is empty.
  return metadata.contains(kAssetInputsKey) &&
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
  return references.Build(registry, exporters, error);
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

bool Cook(
    const TString& root, ResourceFilesContext& context, std::string& error) {
  auto& asset{context.asset_descr};
  Json source{};
  const auto path{GetCanonicalPath(asset.asset_abs_path)};
  if (!IsPathWithin(path, root) ||
      !ReadJsonAsset(path, context.allocator, source) ||
      !source.is_object() ||
      source.size() != 3 ||
      !source.contains("schemas") ||
      source["schemas"].empty() ||
      !source.contains("type") ||
      !source["type"].is_string() ||
      !source.contains("value")) {
    error = "expected a .cdata object containing schemas, type and value";
    return false;
  }

  prism::schema::Registry registry{};
  ReferenceSchema references{};
  if (!PrismExporter::LoadSchemas(
          context.exporters, root, source["schemas"], context.allocator,
          registry, references, asset.metadata, error))
    return false;
  const auto& name{source["type"].get_ref<const std::string&>()};
  AssetReferences inputs{root, context.exporters, asset.metadata};
  const auto* type{registry.FindType(name)};
  if (!type || type->kind != prism::schema::Kind::Structure) {
    error = "unknown or non-structure root type: " + name;
    return false;
  }

  const auto& codec{context.exporters.GetBindings().codec};
  if (!references.Visit(*type, source["value"], &inputs, {}, error))
    return false;
  std::vector<u8> payload{};
  if (!PrismExporter::EncodeValue(
          codec, *type, source["value"], payload, error))
    return false;
  if (!PackValue(context, name, payload)) {
    error = "could not pack Prism resource";
    return false;
  }

  asset.metadata["prism_type"] = name;
  return true;
}
}  // namespace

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
