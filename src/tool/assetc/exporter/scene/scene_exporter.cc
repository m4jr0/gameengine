// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "assetc_pch.h"

#include "exporter/scene/scene_exporter.h"

#include <fstream>
#include <set>
#include <vector>

#include "nlohmann/json.hpp"

#include "asset_utils.h"
#include "comet/core/string/unicode.h"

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
  if (str.size() != 36) return false;
  usize count{0};
  scene::SceneEntityId decoded{};
  for (usize i{0}; i < str.size(); ++i) {
    const auto c{str[i]};
    if (i == 8 || i == 13 || i == 18 || i == 23) {
      if (c != '-') return false;
      continue;
    }
    u64 digit{};
    if (c >= '0' && c <= '9') digit = c - '0';
    else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
    else return false;
    auto& half{count++ < 16 ? decoded.high : decoded.low};
    half = (half << 4) | digit;
  }
  if (!scene::IsValid(decoded)) return false;
  id = decoded;
  return true;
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
    u32 code{};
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

bool ReadDocument(const Json& value, scene::SceneDocument& document,
                  memory::Allocator* allocator) {
  if (!HasOnlyKeys(value, {"version", "name", "entities"}) ||
      !value.contains("version") || !value["version"].is_number_unsigned() ||
      value["version"] != scene::kSceneDocumentVersion ||
      !value.contains("entities") || !value["entities"].is_array() ||
      value["entities"].size() > resource::kMaxSceneEntityCount) return false;
  if (value.contains("name") &&
      !ReadString(value["name"], document.name, allocator)) return false;
  for (const auto& raw : value["entities"]) {
    if (!HasOnlyKeys(raw, {"id", "parent", "name", "components"}) ||
        !raw.contains("id")) return false;
    scene::SceneEntity entity{};
    if (!ReadId(raw["id"], entity.id)) return false;
    if (raw.contains("parent") && !raw["parent"].is_null() &&
        !ReadId(raw["parent"], entity.parent_id)) return false;
    if (raw.contains("name") &&
        !ReadString(raw["name"], entity.name, allocator)) return false;
    if (raw.contains("components")) {
      const auto& components{raw["components"]};
      if (!HasOnlyKeys(components, {"comet.scene.Transform",
                                    "comet.scene.StaticModel"})) return false;
      if (components.contains("comet.scene.Transform")) {
        scene::SceneTransformEntry entry{};
        entry.entity_id = entity.id;
        if (!ReadTransform(components["comet.scene.Transform"], entry.data))
          return false;
        document.transforms.PushLast(std::move(entry));
      }
      if (components.contains("comet.scene.StaticModel")) {
        const auto& model{components["comet.scene.StaticModel"]};
        scene::SceneStaticModelEntry entry{};
        entry.entity_id = entity.id;
        if (!HasOnlyKeys(model, {"asset"}) || !model.contains("asset") ||
            !ReadString(model["asset"], entry.data.asset_path, allocator))
          return false;
        document.static_models.PushLast(std::move(entry));
      }
    }
    document.entities.PushLast(std::move(entity));
  }
  return true;
}
}  // namespace

bool SceneExporter::IsCompatible(CTStringView extension) const {
  return extension == COMET_TCHAR("cscene");
}

void SceneExporter::PopulateFiles(ResourceFilesContext& context) const {
  constexpr usize kMaxSourceSize{128 * 1024 * 1024};
  const auto& path{context.asset_descr.asset_abs_path};
  Array<schar> bytes{context.allocator};
  bool read{false};
  struct ReadParams {
    CTStringView path;
    std::ifstream stream{};
    usize size{0};
    Array<schar>* bytes{nullptr};
    bool read{false};
  } params{path, {}, 0, &bytes, false};
  auto& scheduler{job::Scheduler::Get()};
  {
    job::CounterGuard guard{};
    scheduler.KickAndWait(job::GenerateIOJobDescr(
        [](job::IOJobParamsHandle handle) {
          auto& params{*static_cast<ReadParams*>(handle)};
          if (!OpenFileToReadFrom(params.path, params.stream, true, true))
            return;
          const auto size{params.stream.tellg()};
          if (size <= std::streampos{0} ||
              size > std::streampos{static_cast<std::streamoff>(
                         kMaxSourceSize)}) {
            CloseFile(params.stream);
            return;
          }
          params.size = static_cast<usize>(size);
        }, &params, guard.GetCounter()));
  }
  if (params.size != 0) {
    bytes.Resize(params.size);
    job::CounterGuard guard{};
    scheduler.KickAndWait(job::GenerateIOJobDescr(
        [](job::IOJobParamsHandle handle) {
          auto& params{*static_cast<ReadParams*>(handle)};
          params.stream.seekg(0);
          params.stream.read(params.bytes->GetData(),
                             static_cast<std::streamsize>(params.size));
          params.read = params.stream.good();
          CloseFile(params.stream);
        }, &params, guard.GetCounter()));
    read = params.read;
  }

  auto document{scene::GenerateSceneDocument(context.allocator)};
  bool valid{false};
  if (read) {
    try {
      bool duplicate{false};
      std::vector<std::set<Json::string_t>> keys{};
      const auto callback = [&](int, Json::parse_event_t event, Json& value) {
        if (event == Json::parse_event_t::object_start) keys.emplace_back();
        else if (event == Json::parse_event_t::object_end) keys.pop_back();
        else if (event == Json::parse_event_t::key &&
                 !keys.back().insert(value.get<Json::string_t>()).second)
          duplicate = true;
        return true;
      };
      const auto json = Json::parse(bytes.GetData(),
                                    bytes.GetData() + bytes.GetSize(),
                                    callback, false);
      valid = !duplicate && ReadDocument(json, document, context.allocator);
      if (valid) {
        const auto result{scene::ValidateSceneDocument(document, context.allocator)};
        valid = result.IsValid();
        if (!valid) {
          COMET_LOG_ERROR(LoggerType::External, "SceneExporter::PopulateFiles",
                          "scene validation failed", "asset_path", path,
                          "error", ToUnderlying(result.error));
        }
      } else {
        COMET_LOG_ERROR(LoggerType::External, "SceneExporter::PopulateFiles",
                        "invalid JSON scene document", "asset_path", path);
      }
    } catch (const Json::exception& error) {
      COMET_LOG_ERROR(LoggerType::External, "SceneExporter::PopulateFiles",
                      "scene JSON processing failed", "asset_path", path,
                      "error", error.what());
      valid = false;
    }
  } else {
    COMET_LOG_ERROR(LoggerType::External, "SceneExporter::PopulateFiles",
                    "unable to read scene source", "asset_path", path);
  }

  if (valid) {
    for (const auto& entry : document.static_models) {
      auto model_path{GetRootAssetPath()};
      model_path.Append(COMET_TCHAR("/"));
      model_path.Append(entry.data.asset_path);
      if (!IsModelAssetExtension(GetExtension(entry.data.asset_path)) ||
          !IsFile(model_path)) {
        COMET_LOG_ERROR(LoggerType::External, "SceneExporter::PopulateFiles",
                        "missing or unsupported model asset", "asset_path", path,
                        "model_path", model_path);
        valid = false;
        break;
      }
    }
  }

  resource::SceneResource cooked{};
  const auto id{resource::GenerateResourceIdFromPath<resource::SceneResource>(
      context.asset_descr.asset_path)};
  if (valid && resource::CookSceneResource(document, id, context.allocator,
                                           cooked)) {
    auto file{resource::PackSceneResource(cooked, context.allocator)};
    if (file.resource_id != resource::kInvalidRawResourceId) {
      context.files.PushLast(std::move(file));
      return;
    }
  }

  COMET_LOG_ERROR(LoggerType::External, "SceneExporter::PopulateFiles",
                  "invalid scene asset", "asset_path", path);
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
