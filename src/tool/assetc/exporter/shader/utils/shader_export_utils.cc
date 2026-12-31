// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "shader_export_utils.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>

#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/logger/logging.h"
#include "comet/core/reflection/reflection.h"
#include "comet/core/string/fixed_text.h"
#include "comet/core/string/tmp_tchar_buffer.h"
#include "comet/data/resource/asset_path.h"
#include "json_field.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
using Json = nlohmann::json;

// Keep the alternate spellings accepted by existing .cshader files.
// The canonical spellings live on the corresponding Prism enum members.
std::string_view CanonicalVariableType(std::string_view name) {
  if (name == "svec2") return "s32vec2";
  if (name == "svec3") return "s32vec3";
  if (name == "svec4") return "s32vec4";
  if (name == "mat2") return "mat2x2";
  if (name == "mat3") return "mat3x3";
  if (name == "mat4") return "mat4x4";
  return name;
}

struct ShaderReader {
  memory::Allocator* allocator;

  template <typename T>
    requires(is_same_v<T, bool> || is_same_v<T, u32>)
  bool Read(const Json& value, T& out) const {
    return ReadJsonField(value, out);
  }

  template <usize N>
  bool Read(const Json& value, FixedText<N>& out) const {
    if (!value.is_string()) return false;
    const auto& text{value.get_ref<const Json::string_t&>()};
    if (text.find('\0') != Json::string_t::npos) return false;
    return out.Assign(text.data(), text.size());
  }

  template <typename T>
    requires(is_enum_v<T>)
  bool Read(const Json& value, T& out) const {
    if (!value.is_string()) return false;
    std::string_view name{value.get_ref<const Json::string_t&>()};
    if constexpr (is_same_v<T, render::ShaderVariableType>) {
      name = CanonicalVariableType(name);
    }

    return TryParsePrismEnum(name, out);
  }

  bool Read(const Json& value, resource::ShaderModuleResourceId& out) const {
    if (!value.is_string()) return false;
    const auto& path{value.get_ref<const Json::string_t&>()};
    if (!resource::IsCanonicalAssetPath(path.data(), path.size())) return false;

    const TmpTCharBuffer module_path{path.c_str(), path.size()};
    out = resource::GenerateResourceIdFromPath<resource::ShaderModuleResource>(
        module_path.GetView());
    return out.IsValid();
  }

  // The authored list of stages becomes a bit mask in the cooked record.
  bool Read(const Json& value, render::ShaderStageFlags& out) const {
    if (!value.is_array()) return false;
    out = render::kShaderStageFlagBitsNone;
    for (const auto& item : value) {
      render::ShaderStage stage{};
      if (!Read(item, stage)) return false;
      switch (stage) {
        case render::ShaderStage::Compute:
          out |= render::kShaderStageFlagBitsCompute;
          break;
        case render::ShaderStage::Vertex:
          out |= render::kShaderStageFlagBitsVertex;
          break;
        case render::ShaderStage::Fragment:
          out |= render::kShaderStageFlagBitsFragment;
          break;
        default:
          return false;
      }
    }

    return true;
  }

  template <typename T>
  bool Read(const Json& value, Array<T>& out) const {
    if (!value.is_array()) return false;

    out = Array<T>{allocator};
    out.Reserve(value.size());
    for (const auto& item : value) {
      if (!Read(item, out.EmplaceLast())) return false;
    }

    return true;
  }

  template <reflection::Reflected T>
  bool Read(const Json& value, T& out) const {
    if (!value.is_object()) return false;

    usize matched{0};
    const bool valid{
        reflection::CheckAllProperties<T>([&](const auto& property) {
          const auto* key{property.GetAuthoredName()};
          const auto it{value.find(key)};
          if (it == value.end()) {
            if (!property.authoring.is_required) return true;
            COMET_LOG_ERROR(
                LoggerType::External, "ShaderReader::Read",
                "missing shader field", "field", key);
            return false;
          }

          if (!Read(*it, out.*property.member)) {
            COMET_LOG_ERROR(
                LoggerType::External, "ShaderReader::Read",
                "invalid shader field", "field", key);
            return false;
          }

          ++matched;
          return true;
        })};

    if (!valid) return false;
    if (matched != value.size()) {
      COMET_LOG_ERROR(
          LoggerType::External, "ShaderReader::Read", "unknown shader field",
          "record", reflection::ReflectionTraits<T>::kPrismName);
      return false;
    }

    return true;
  }
};
}  // namespace

bool ReadShaderDescr(
    const Json& value, memory::Allocator* allocator,
    resource::ShaderResourceDescr& descr) {
  return ShaderReader{allocator}.Read(value, descr);
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
