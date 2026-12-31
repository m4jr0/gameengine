// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_JSON_FIELD_H_
#define COMET_TOOL_ASSETC_JSON_FIELD_H_

// External. ///////////////////////////////////////////////////////////////////
#include <initializer_list>

#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/math/quaternion.h"
#include "comet/core/math/vector.h"
#include "comet/core/string/tstring.h"

namespace comet {
namespace tool {
namespace assetc {
// A flag list uses the authored spelling of each bit.
// Never publish a partial mask when an element is unknown, repeated or
// incompatible.
template <typename T>
concept PrismFlags =
    requires(const schar* name, T& flag) { TryParsePrismFlag(name, flag); };

template <PrismFlags T>
[[nodiscard]] bool ReadJsonFlags(
    const nlohmann::json& value, underlying_type_t<T>& out) {
  if (!value.is_array()) return false;

  underlying_type_t<T> mask{0};

  for (const auto& item : value) {
    if (!item.is_string()) return false;

    T bit{};
    const auto& name{item.get_ref<const nlohmann::json::string_t&>()};
    if (!TryParsePrismFlag(name, bit) ||
        (mask & bit) != 0 ||
        (bit == T{} && value.size() != 1)) {
      return false;
    }

    mask |= bit;
  }

  if (!ValidatePrism(static_cast<T>(mask))) return false;
  out = mask;
  return true;
}

[[nodiscard]] bool HasOnlyJsonKeys(
    const nlohmann::json& value, std::initializer_list<const schar*> keys);

// Check the JSON type and representation here. Each asset owns its domain
// rules.
[[nodiscard]] bool ReadJsonField(const nlohmann::json& value, f32& out);
[[nodiscard]] bool ReadJsonField(const nlohmann::json& value, bool& out);
[[nodiscard]] bool ReadJsonField(const nlohmann::json& value, u32& out);
[[nodiscard]] bool ReadJsonField(const nlohmann::json& value, math::Vec3& out);
// Quaternion fields use constructor order (w, x, y, z).
[[nodiscard]] bool ReadJsonField(const nlohmann::json& value, math::Quat& out);
[[nodiscard]] bool ReadJsonField(
    const nlohmann::json& value, TString& out, memory::Allocator* allocator);
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_JSON_FIELD_H_
