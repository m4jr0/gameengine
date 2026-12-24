// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "exporter/prism/prism_exporter.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "asset_utils.h"
#include "comet/core/serialization/serialization.h"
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

bool LoadSchemas(
    const TString& root, const Json& paths, memory::Allocator* allocator,
    prism::schema::Registry& registry, Json& stamps, std::string& error) {
  if (!paths.is_array() || paths.empty()) {
    error = "expected a nonempty schemas array";
    return false;
  }

  constexpr usize kMaxSchemaBytes{64 * 1024 * 1024};
  usize remaining{kMaxSchemaBytes};
  stamps = Json::object();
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

bool PackValue(
    ResourceFilesContext& context, const std::string& name,
    const std::vector<u8>& payload) {
  // Keep game types separate from built-in resource names.
  const auto tag{"prism:" + name};
  const auto type{COMET_STRING_ID(tag.c_str())};
  const auto id{HashCombine(
      COMET_STRING_ID(context.asset_descr.asset_path.GetCTStr()), type)};
  if (type == resource::kInvalidResourceTypeId ||
      id == resource::kInvalidRawResourceId) {
    return false;
  }

  resource::ResourceFile file{
      .resource_id = id,
      .resource_type_id = type,
      .compression_mode = resource::CompressionMode::None,
      .descr = Array<u8>{context.allocator},
      .data = Array<u8>{context.allocator},
  };
  file.descr_size = file.packed_descr_size = name.size();
  file.descr.Resize(name.size());
  memory::CopyMemory(file.descr.GetData(), name.data(), name.size());

  // Use the ordinary Comet identity prefix. The schema and field names stay
  // on the tool side and the record follows the prefix without padding.
  file.data_size = file.packed_data_size =
      sizeof(id) + sizeof(type) + payload.size();
  file.data.Resize(file.data_size);
  serialization::BinaryWriter writer{file.data.GetData(), file.data_size};
  if (!serialization::Serialize(writer, id)) return false;
  if (!serialization::Serialize(writer, type)) return false;
  if (!payload.empty() && !writer.WriteBytes(payload.data(), payload.size()))
    return false;
  if (!resource::ValidateResourceFile(file)) return false;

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
      !source.contains("type") ||
      !source["type"].is_string() ||
      !source.contains("value")) {
    error = "expected a .cdata object containing schemas, type and value";
    return false;
  }

  prism::schema::Registry registry{};
  if (!LoadSchemas(
          root, source["schemas"], context.allocator, registry,
          asset.metadata[kSchemasKey], error))
    return false;
  const auto& name{source["type"].get_ref<const std::string&>()};
  const auto* type{registry.FindType(name)};
  if (!type || type->kind != prism::schema::Kind::Structure) {
    error = "unknown or non-structure root type: " + name;
    return false;
  }

  const auto& codec{GetCometValueCodec()};
  prism::schema::Value value{};
  if (!prism::schema::ParseJsonValue(
          codec, *type, source["value"], value, error))
    return false;
  std::vector<u8> payload{};
  if (!codec.Serialize(*type, value, payload, error)) return false;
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
  const auto schemas{metadata.find(kSchemasKey)};
  if (schemas == metadata.end() || !schemas->is_object() || schemas->empty())
    return false;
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
