// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SCHEMA_VALUE_H_
#define PRISM_SCHEMA_VALUE_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/schema/registry.h"
#include "prism/validation.h"

namespace prism {
namespace schema {
// Values own their contents. The schema supplies scalar widths and field order.
struct Value {
  using Array = std::vector<Value>;
  using Object = std::map<std::string, Value, std::less<>>;

  std::variant<PrimitiveValue, std::string, Array, Object> data{};
  bool operator==(const Value&) const = default;
};

enum class Container { Utf8, Array, FixedArray };

// Homogeneous native values are stored in wire order. A binding can map
// each component to a different position in authored JSON.
struct ScalarTuple {
  PrimitiveType component{};
  std::size_t count{0};
  std::size_t (*json_index)(std::size_t){nullptr};
};

struct BoundedUtf8 {
  std::size_t max_bytes{0};
};

struct ValueCodec {
  // Native declarations carry no implicit storage or constructor semantics.
  std::map<
      std::string, std::variant<PrimitiveType, Container, ScalarTuple, BoundedUtf8>,
      std::less<>>
      layouts{};
  std::map<std::string, PrimitiveValue, std::less<>> scalar_defaults{};
  std::function<Value(const Property&)> resolve_default{};
  std::size_t max_depth{64};
  std::size_t max_values{1'000'000};
  std::size_t max_bytes{64 * 1024 * 1024};

  [[nodiscard]] bool MakeDefault(
      const Type& type, Value& output, std::string& error,
      ValidationDiagnostic* diagnostic = nullptr) const;
  [[nodiscard]] bool Parse(
      const Type& type, std::string_view json, Value& output,
      std::string& error, ValidationDiagnostic* diagnostic = nullptr) const;
  [[nodiscard]] bool Serialize(
      const Type& type, const Value& value, std::vector<std::uint8_t>& output,
      std::string& error, ValidationDiagnostic* diagnostic = nullptr) const;
  [[nodiscard]] bool Deserialize(
      const Type& type, std::span<const std::uint8_t> bytes, Value& output,
      std::string& error, ValidationDiagnostic* diagnostic = nullptr) const;
};
}  // namespace schema
}  // namespace prism

#endif  // PRISM_SCHEMA_VALUE_H_
