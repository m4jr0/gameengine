// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "exporter/prism/prism_exporter.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "asset_utils.h"
#include "comet/data/resource/prism/prism_resource.h"
#include "exporter/prism/comet_bindings.h"
#include "prism/schema/json.h"

namespace comet::tool::assetc {
namespace {
using Json = nlohmann::json;

constexpr auto kSchemasKey{"prism_schemas"};
constexpr auto kSourceKey{"prism_source"};

// Keep the filesystem clock's native precision. A schema can be regenerated
// multiple times in one second during an incremental build.
std::optional<s64> ModificationStamp(CTStringView path) {
  std::error_code error{};
  const auto time{std::filesystem::last_write_time(path.GetCTStr(), error)};
  if (error) return {};
  return time.time_since_epoch().count();
}

TString ResolveSchemaPath(const TString& root, const std::string& path) {
  if (!IsRelativeAssetPath(path) || !path.ends_with(".schema.json")) return {};
  const auto relative{GetPathFromUtf8(path.c_str())};
  if (relative.IsEmpty()) return {};
  auto file{GetCanonicalPath(root / relative)};
  if (!IsPathWithin(file, root) || !IsFile(file)) return {};
  return file;
}

}  // namespace

bool PrismExporter::LoadSchemas(
    const TString& root, const Json& paths, memory::Allocator* allocator,
    prism::schema::Registry& registry, Json& metadata, std::string& error) {
  auto& stamps{metadata[kSchemasKey]};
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
    const auto file{ResolveSchemaPath(root, path)};
    if (file.IsEmpty() || stamps.contains(path)) {
      error = "invalid or repeated schema path: " + path;
      return false;
    }

    const auto stamp{ModificationStamp(file)};
    auto& bytes{buffers.EmplaceLast(allocator)};
    if (!stamp || !ReadAssetSource(file, remaining, bytes)) {
      error = "cannot read schema within asset root: " + path;
      return false;
    }
    stamps[path] = *stamp;
    remaining -= bytes.GetSize();
    sources.push_back({path, {bytes.GetData(), bytes.GetSize()}});
  }
  return registry.Load(sources, error);
}

bool PrismExporter::EncodeValue(
    const prism::schema::Registry& registry, const std::string& name,
    const Json& source, std::vector<u8>& payload, std::string& error) {
  const auto* type{registry.FindType(name)};
  if (!type || type->kind != prism::schema::Kind::Structure) {
    error = "unknown or non-structure root type: " + name;
    return false;
  }

  const auto& codec{GetCometValueCodec()};
  prism::schema::Value value{};
  if (!prism::schema::ParseJsonValue(codec, *type, source, value, error))
    return false;
  return codec.Serialize(*type, value, payload, error);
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
  const auto stamp{ModificationStamp(path)};
  if (!stamp ||
      !IsPathWithin(path, root) ||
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
  if (!PrismExporter::LoadSchemas(
          root, source["schemas"], context.allocator, registry, asset.metadata,
          error))
    return false;
  const auto& name{source["type"].get_ref<const std::string&>()};
  std::vector<u8> payload{};
  if (!PrismExporter::EncodeValue(
          registry, name, source["value"], payload, error))
    return false;
  if (!PackValue(context, name, payload)) {
    error = "could not pack Prism resource";
    return false;
  }

  asset.metadata[kSourceKey] = *stamp;
  asset.metadata["prism_type"] = name;
  return true;
}
}  // namespace

bool PrismExporter::InputsMatch(
    CTStringView source, CTStringView root, const Json& metadata) {
  const auto stamp{ModificationStamp(source)};
  if (!stamp ||
      !metadata.contains(kSourceKey) ||
      metadata[kSourceKey] != *stamp)
    return false;
  return metadata.contains(kSchemasKey) &&
         !metadata[kSchemasKey].empty() &&
         SchemasMatch(root, metadata);
}

bool PrismExporter::SchemasMatch(CTStringView root, const Json& metadata) {
  const auto schemas{metadata.find(kSchemasKey)};
  if (schemas == metadata.end() || !schemas->is_object()) return false;
  const auto canonical{GetCanonicalPath(root)};
  for (auto it{schemas->begin()}; it != schemas->end(); ++it) {
    const auto path{ResolveSchemaPath(canonical, it.key())};
    if (path.IsEmpty()) return false;
    const auto current{ModificationStamp(path)};
    if (!current || *current != it.value()) return false;
  }
  return true;
}

bool PrismExporter::IsCompatible(CTStringView extension) const {
  return extension == COMET_TCHAR("cdata");
}

void PrismExporter::PopulateFiles(ResourceFilesContext& context) const {
  std::string error{};
  if (!Cook(GetCanonicalPath(GetRootAssetPath()), context, error)) {
    COMET_LOG_ERROR(
        LoggerType::External, "PrismExporter::PopulateFiles",
        "could not cook data asset", "asset_path",
        context.asset_descr.asset_abs_path, "error", error.c_str());
  }
}
}  // namespace comet::tool::assetc
