// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "json_field.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/string/unicode.h"

namespace comet {
namespace tool {
namespace assetc {
using Json = nlohmann::json;

namespace {
template <usize N>
bool ReadFloats(const Json& value, f32 (&out)[N]) {
  if (!value.is_array() || value.size() != N) return false;
  for (usize i{0}; i < N; ++i) {
    if (!ReadJsonField(value[i], out[i])) return false;
  }
  return true;
}
}  // namespace

bool HasOnlyJsonKeys(
    const Json& value, std::initializer_list<const schar*> keys) {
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

bool ReadJsonField(const Json& value, f32& out) {
  if (!value.is_number()) return false;
  out = value.get<f32>();
  return true;
}

bool ReadJsonField(const Json& value, bool& out) {
  if (!value.is_boolean()) return false;
  out = value.get<bool>();
  return true;
}

bool ReadJsonField(const Json& value, u32& out) {
  // Check representability before narrowing. The domain owns reserved IDs.
  if (!value.is_number_unsigned() || value.get<u64>() > kU32Max) return false;
  out = value.get<u32>();
  return true;
}

bool ReadJsonField(const Json& value, math::Vec3& out) {
  f32 values[3]{};
  if (!ReadFloats(value, values)) return false;
  out = math::Vec3{values[0], values[1], values[2]};
  return true;
}

bool ReadJsonField(const Json& value, math::Quat& out) {
  f32 values[4]{};
  if (!ReadFloats(value, values)) return false;
  out = math::Quat{values[0], values[1], values[2], values[3]};
  return true;
}

bool ReadJsonField(
    const Json& value, TString& str, memory::Allocator* allocator) {
  if (!value.is_string()) return false;
  const auto& raw{value.get_ref<const Json::string_t&>()};
  if (raw.find('\0') != Json::string_t::npos) return false;
  str = TString::WithAllocator(allocator);
#ifdef COMET_WIDE_TCHAR
  str.Resize(raw.size());
  usize written{0};
  for (usize offset{0}; offset < raw.size();) {
    u32 code{0};
    if (!unicode::DecodeUtf8(
            reinterpret_cast<const u8*>(raw.data()), raw.size(), offset, code))
      return false;
    written += unicode::EncodeWide(code, str.GetTStr() + written);
  }
  str.Resize(written);
#else
  str.Append(raw.data(), raw.size());
#endif
  return true;
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
