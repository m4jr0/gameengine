// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "assetc_pch.h"

#include "exporter/scene/scene_exporter.h"

#include <cmath>
#include <fstream>
#include <set>
#include <vector>

#include "assimp/Importer.hpp"
#include "nlohmann/json.hpp"

#include "asset_utils.h"
#include "comet/core/string/unicode.h"
#include "exporter/assimp_utils.h"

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
bool ReadDocument(const Json& value, scene::SceneDocument& document,
                  memory::Allocator* allocator,
                  std::set<Json::string_t>& mesh_assets) {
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
                                    "comet.scene.StaticModel",
                                    "comet.scene.Mesh",
                                    "comet.scene.Skeleton",
                                    "comet.scene.SkinnedMesh",
                                    "comet.scene.Animation",
                                    "comet.scene.Light",
                                    "comet.scene.Camera"})) return false;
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
      if (components.contains("comet.scene.Mesh")) {
        const auto& mesh{components["comet.scene.Mesh"]};
        scene::SceneMeshEntry entry{};
        entry.entity_id = entity.id;
        if (!HasOnlyKeys(mesh, {"asset", "mesh_id"}) ||
            !mesh.contains("asset") || !mesh.contains("mesh_id") ||
            !ReadString(mesh["asset"], entry.data.asset_path, allocator) ||
            !mesh["mesh_id"].is_number_unsigned() ||
            mesh["mesh_id"] == 0 || mesh["mesh_id"] >= kU32Max) return false;
        entry.data.mesh_id = mesh["mesh_id"].get<u32>();
        mesh_assets.insert(mesh["asset"].get<Json::string_t>());
        document.meshes.PushLast(std::move(entry));
      }
      if (components.contains("comet.scene.Skeleton")) {
        const auto& skeleton{components["comet.scene.Skeleton"]};
        scene::SceneSkeletonEntry entry{};
        entry.entity_id = entity.id;
        if (!HasOnlyKeys(skeleton, {"asset"}) || !skeleton.contains("asset") ||
            !ReadString(skeleton["asset"], entry.data.asset_path, allocator))
          return false;
        mesh_assets.insert(skeleton["asset"].get<Json::string_t>());
        document.skeletons.PushLast(std::move(entry));
      }
      if (components.contains("comet.scene.SkinnedMesh")) {
        const auto& mesh{components["comet.scene.SkinnedMesh"]};
        scene::SceneSkinnedMeshEntry entry{};
        entry.entity_id = entity.id;
        if (!HasOnlyKeys(mesh, {"asset", "mesh_id", "skeleton"}) ||
            !mesh.contains("asset") || !mesh.contains("mesh_id") ||
            !mesh.contains("skeleton") ||
            !ReadString(mesh["asset"], entry.data.asset_path, allocator) ||
            !ReadId(mesh["skeleton"], entry.data.skeleton_entity_id) ||
            !mesh["mesh_id"].is_number_unsigned() ||
            mesh["mesh_id"] == 0 || mesh["mesh_id"] >= kU32Max) return false;
        entry.data.mesh_id = mesh["mesh_id"].get<u32>();
        mesh_assets.insert(mesh["asset"].get<Json::string_t>());
        document.skinned_meshes.PushLast(std::move(entry));
      }
      if (components.contains("comet.scene.Animation")) {
        const auto& anim{components["comet.scene.Animation"]};
        scene::SceneAnimationEntry entry{};
        entry.entity_id = entity.id;
        if (!HasOnlyKeys(anim, {"asset", "clip", "speed", "loop"}) ||
            !anim.contains("asset") || !anim.contains("clip") ||
            !ReadString(anim["asset"], entry.data.asset_path, allocator) ||
            !ReadString(anim["clip"], entry.data.clip, allocator)) return false;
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
      }

      if (components.contains("comet.scene.Light")) {
        scene::SceneLightEntry entry{};
        entry.entity_id = entity.id;
        if (!ReadLight(components["comet.scene.Light"], entry.data)) return false;
        document.lights.PushLast(std::move(entry));
      }
      if (components.contains("comet.scene.Camera")) {
        scene::SceneCameraEntry entry{};
        entry.entity_id = entity.id;
        if (!ReadCamera(components["comet.scene.Camera"], entry.data)) return false;
        document.cameras.PushLast(std::move(entry));
      }

    }
    document.entities.PushLast(std::move(entity));
  }
  return true;
}

// The scene and model exporters run independently, so validate against the
// source instead of depending on the order in which cooked files are written.
bool LoadMeshCatalog(CTStringView path, memory::Allocator* allocator,
                           Array<u8>& catalog,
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

  catalog = Array<u8>{allocator};
  catalog.Resize(scene->mNumMeshes);
  for (auto& available : catalog) available = 0;
  Array<const aiNode*> stack{allocator};
  stack.PushLast(scene->mRootNode);
  while (!stack.IsEmpty()) {
    const auto* node{stack.TakeLast()};
    for (u32 i{0}; i < node->mNumMeshes; ++i) {
      const auto index{node->mMeshes[i]};
      if (index >= catalog.GetSize()) return false;
      catalog[index] = clips == nullptr || scene->mMeshes[index]->HasBones();
    }
    for (u32 i{0}; i < node->mNumChildren; ++i)
      stack.PushLast(node->mChildren[i]);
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
  std::set<Json::string_t> mesh_assets{};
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
      valid = !duplicate &&
              ReadDocument(json, document, context.allocator, mesh_assets);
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

  if (valid) {
    Map<resource::StaticModelResourceId, Array<u8>> catalogs{context.allocator};
    for (const auto& entry : document.meshes) {
      const auto model_id{
          resource::GenerateResourceIdFromPath<resource::StaticModelResource>(
              entry.data.asset_path)};
      const auto* catalog{catalogs.TryGet(model_id)};
      if (catalog == nullptr) {
        auto model_path{GetRootAssetPath()};
        model_path.Append(COMET_TCHAR("/"));
        model_path.Append(entry.data.asset_path);
        Array<u8> loaded{context.allocator};
        if (IsModelAssetExtension(GetExtension(entry.data.asset_path)) &&
            IsFile(model_path) &&
            LoadMeshCatalog(model_path, context.allocator, loaded)) {
          catalogs.Set(model_id, std::move(loaded));
          catalog = catalogs.TryGet(model_id);
        }
      }
      if (catalog == nullptr || entry.data.mesh_id > catalog->GetSize() ||
          !(*catalog)[entry.data.mesh_id - 1]) {
        COMET_LOG_ERROR(LoggerType::External, "SceneExporter::PopulateFiles",
                        "missing or unsupported static mesh subasset",
                        "asset_path", path, "model_path", entry.data.asset_path,
                        "mesh_id", entry.data.mesh_id);
        valid = false;
        break;
      }
    }
  }

  if (valid) {
    struct SkinCatalog {
      Array<u8> meshes{};
      std::set<resource::RawResourceId> clips{};
    };
    Map<resource::SkeletonResourceId, SkinCatalog> catalogs{context.allocator};
    for (const auto& entry : document.skeletons) {
      const auto id{resource::GenerateResourceIdFromPath<resource::SkeletonResource>(
          entry.data.asset_path)};
      if (catalogs.TryGet(id)) continue;
      auto model_path{GetRootAssetPath()};
      model_path.Append(COMET_TCHAR("/"));
      model_path.Append(entry.data.asset_path);
      SkinCatalog catalog{};
      if (!IsModelAssetExtension(GetExtension(entry.data.asset_path)) ||
          !IsFile(model_path) ||
          !LoadMeshCatalog(model_path, context.allocator, catalog.meshes,
                                 &catalog.clips, entry.data.asset_path)) {
        valid = false; break;
      }
      catalogs.Set(id, std::move(catalog));
    }
    for (const auto& entry : document.skinned_meshes) {
      const auto id{resource::GenerateResourceIdFromPath<resource::SkeletonResource>(
          entry.data.asset_path)};
      const auto* catalog{catalogs.TryGet(id)};
      if (!catalog || entry.data.mesh_id > catalog->meshes.GetSize() ||
          !catalog->meshes[entry.data.mesh_id - 1]) { valid = false; break; }
    }
    for (const auto& entry : document.animations) {
      const auto id{resource::GenerateResourceIdFromPath<resource::SkeletonResource>(
          entry.data.asset_path)};
      const auto* catalog{catalogs.TryGet(id)};
      auto qualified{TString::WithAllocator(context.allocator)};
      qualified.Append(entry.data.asset_path);
      qualified.Append(COMET_TCHAR("|"));
      qualified.Append(entry.data.clip);
      if (!catalog || !catalog->clips.contains(
          resource::GetRaw(animation::GenerateAnimationClipId(CTStringView{qualified})))) { valid = false; break; }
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
      context.asset_descr.metadata[kCometEditorAssetMetadataKeySceneResourceVersion] =
          resource::kSceneResourceVersion;
      context.asset_descr.metadata[kCometEditorAssetMetadataKeySceneMeshAssets] =
          mesh_assets;
      return;
    }
  }

  COMET_LOG_ERROR(LoggerType::External, "SceneExporter::PopulateFiles",
                  "invalid scene asset", "asset_path", path);
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
