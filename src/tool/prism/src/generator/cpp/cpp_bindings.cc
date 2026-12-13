// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <sstream>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "cpp_detail.h"
namespace prism {
namespace cpp_detail {
std::string QualifiedName(const DeclaredType& type) {
  std::size_t size{type.name.size() + type.namespace_segments.size()};
  for (const auto& segment : type.namespace_segments) size += segment.size();

  std::string name{};
  name.reserve(size);

  for (const auto& segment : type.namespace_segments) {
    name += segment;
    name += '.';
  }

  name += type.name;
  return name;
}
}  // namespace cpp_detail

namespace {
constexpr std::string_view kNative{"native"};
constexpr std::string_view kInclude{"include"};

bool ParseNativeBinding(std::istream& row,
                        std::map<std::string, CppNativeBinding>& bindings) {
  std::string name{}, type{}, header{}, extra{};

  if (!(row >> name >> type >> header) || row >> extra || header.size() < 3 ||
      header.front() != '"' || header.back() != '"') {
    return false;
  }

  return bindings
      .emplace(name,
               CppNativeBinding{
                   .type = type,
                   .include = header.substr(1, header.size() - 2),
               })
      .second;
}

bool ParseIncludeBinding(std::string_view value, CppBindings& bindings) {
  if (value.size() < 3 || !((value.front() == '<' && value.back() == '>') ||
                            (value.front() == '"' && value.back() == '"'))) {
    return false;
  }

  bindings.includes.emplace_back(value);
  return true;
}

bool ParsePrimitiveBinding(std::string_view key, const std::string& value,
                           CppBindings& bindings) {
  PrimitiveType type{};
  return ResolvePrimitive(key, type) &&
         bindings.types.emplace(type, value).second;
}

bool ParseBindingLine(const std::string& line, CppBindings& bindings) {
  std::istringstream row{line};
  std::string key{}, value{}, extra{};

  if (!(row >> key) || key.starts_with('#')) {
    return true;
  }

  if (key == kNative) {
    return ParseNativeBinding(row, bindings.native_types);
  }

  if (key == "constant") {
    return ParseNativeBinding(row, bindings.native_constants);
  }

  if (!(row >> value) || row >> extra) {
    return false;
  }

  if (key == "reflection") {
    if (value != "comet" || bindings.comet_reflection) return false;
    bindings.comet_reflection = true;
    return true;
  }

  if (key == kInclude) {
    return ParseIncludeBinding(value, bindings);
  }

  return ParsePrimitiveBinding(key, value, bindings);
}
}  // namespace

CppBindings CppBindings::Standard() {
  using T = PrimitiveType;

  return {
      .types = {{T::kBool, "bool"},
                {T::kS8, "::std::int8_t"},
                {T::kS16, "::std::int16_t"},
                {T::kS32, "::std::int32_t"},
                {T::kS64, "::std::int64_t"},
                {T::kU8, "::std::uint8_t"},
                {T::kU16, "::std::uint16_t"},
                {T::kU32, "::std::uint32_t"},
                {T::kU64, "::std::uint64_t"},
                {T::kF32, "float"},
                {T::kF64, "double"}},

      .includes = {"<cstdint>"},
  };
}

bool CppBindings::Parse(std::string_view content, CppBindings& bindings) {
  std::istringstream input{std::string{content}};
  std::string line{};
  CppBindings parsed{};

  while (std::getline(input, line)) {
    if (!ParseBindingLine(line, parsed)) return false;
  }

  if (parsed.types.size() != Standard().types.size()) return false;
  bindings = std::move(parsed);
  return true;
}
}  // namespace prism
