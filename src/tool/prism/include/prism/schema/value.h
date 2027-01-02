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
struct Value {
  using Array = std::vector<Value>;
  using Object = std::map<std::string, Value, std::less<>>;

  std::variant<PrimitiveValue, std::string, Array, Object> data{};
  bool operator==(const Value&) const = default;
};

// TaggedUtf8 carries one named type argument in the schema. Its value
// uses the same JSON string and wire bytes as Utf8, with no tag payload.
enum class Container { Utf8, Array, FixedArray, TaggedUtf8 };

struct ScalarTuple {
  PrimitiveType component{};
  std::size_t count{0};
  std::size_t (*json_index)(std::size_t){nullptr};
};

struct BoundedUtf8 {
  std::size_t max_bytes{0};
};

using NativeLayout =
    std::variant<PrimitiveType, Container, ScalarTuple, BoundedUtf8>;

// A callback consumes exactly one value. Reads and writes past the current
// budget throw and fail the whole traversal, including nested array elements.
class CodecReader {
 public:
  CodecReader(const CodecReader&) = delete;
  CodecReader& operator=(const CodecReader&) = delete;
  CodecReader(std::span<const std::uint8_t> bytes, std::size_t text_limit)
      : bytes_{bytes}, text_limit_{text_limit} {}

  // Check decoded lengths against this budget before expanding text.
  [[nodiscard]] std::size_t MaxTextBytes() const { return text_limit_; }
  [[nodiscard]] std::span<const std::uint8_t> Read(std::size_t count);
  [[nodiscard]] std::size_t Remaining() const { return bytes_.size(); }

 private:
  std::span<const std::uint8_t> bytes_{};
  std::size_t text_limit_{0};
};

class CodecWriter {
 public:
  CodecWriter(const CodecWriter&) = delete;
  CodecWriter& operator=(const CodecWriter&) = delete;
  // A null destination measures an element for an array byte constraint.
  CodecWriter(std::size_t limit, std::vector<std::uint8_t>* destination)
      : limit_{limit}, destination_{destination} {}
  void Write(std::span<const std::uint8_t> bytes);
  [[nodiscard]] std::size_t Size() const { return size_; }

 private:
  std::size_t limit_{0};
  std::vector<std::uint8_t>* destination_{nullptr};
  std::size_t size_{0};
};

// The layout describes the logical value in JSON and in memory. An optional
// pair of callbacks replaces its wire representation. Callbacks must be
// deterministic, reentrant and must never retain borrowed values or buffers.
struct NativeCodec {
  NativeLayout layout{};
  bool (*encode)(const Value&, CodecWriter&, std::string&){nullptr};
  bool (*decode)(CodecReader&, Value&, std::string&){nullptr};
  bool (*validate)(const Value&, std::string&){nullptr};

  NativeCodec& operator=(NativeLayout binding) {
    return *this = NativeCodec{.layout = binding};
  }
};

struct ValueCodec {
  std::map<std::string, NativeCodec, std::less<>> layouts{};

  std::map<std::string, PrimitiveValue, std::less<>> scalar_defaults{};
  std::function<Value(const Property&)> resolve_default{};
  std::size_t max_depth{64};
  std::size_t max_values{1'000'000};
  std::size_t max_bytes{64 * 1024 * 1024};

  [[nodiscard]] bool GenerateDefault(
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
