// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <initializer_list>
#include <utility>

#include "toml++/toml.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "cpp_detail.h"
namespace prism {
namespace cpp_detail {
namespace {
std::string QualifiedName(std::string_view type_name,
                          const std::vector<std::string>& namespace_segments) {
  std::size_t size{type_name.size() + namespace_segments.size()};
  for (const auto& segment : namespace_segments) size += segment.size();

  std::string name{};
  name.reserve(size);

  for (const auto& segment : namespace_segments) {
    name += segment;
    name += '.';
  }

  name += type_name;
  return name;
}
}  // namespace

std::string QualifiedName(const DeclaredType& type) {
  return QualifiedName(type.name, type.namespace_segments);
}

std::string QualifiedName(const DeclaredConstant& constant) {
  return QualifiedName(constant.name, constant.namespace_segments);
}
}  // namespace cpp_detail

namespace {
constexpr std::string_view kInclude{"include"};
constexpr std::string_view kTypes{"types"};
constexpr std::string_view kConstants{"constants"};
constexpr std::string_view kName{"name"};
constexpr std::string_view kTarget{"target"};
constexpr std::string_view kPrimitives{"primitives"};
constexpr std::string_view kNative{"native"};
constexpr std::string_view kReflection{"reflection"};
constexpr std::string_view kBackend{"backend"};
constexpr std::string_view kCpp{"cpp"};
constexpr std::string_view kComet{"comet"};

bool ValidateKeys(const toml::table& table,
                  std::initializer_list<std::string_view> keys) {
  for (const auto& [key, node] : table) {
    if (std::find(keys.begin(), keys.end(), key.str()) == keys.end()) {
      return false;
    }
  }

  return true;
}

bool IsText(std::string_view value) {
  // Include the null character in the set of forbidden characters.
  return !value.empty() &&
         value.find_first_of("\r\n\0", 0, 3) == std::string_view::npos;
}

bool IsHeader(std::string_view value) {
  return IsText(value) && value.find_first_of("\"<>") == std::string_view::npos;
}

bool ParsePrimitiveInclude(const toml::table& table, CppBindings& bindings) {
  if (!table.contains(kInclude)) return true;

  auto header{table[kInclude].value<std::string>()};
  if (!header || !IsText(*header)) return false;

  if (header->starts_with('<') && header->ends_with('>')) {
    if (!IsHeader(std::string_view{*header}.substr(1, header->size() - 2))) {
      return false;
    }

    bindings.includes.push_back(std::move(*header));
    return true;
  }

  if (!IsHeader(*header)) return false;

  std::string quoted{};
  quoted.reserve(header->size() + 2);
  quoted += '"';
  quoted += *header;
  quoted += '"';
  bindings.includes.push_back(std::move(quoted));
  return true;
}

// Parse [primitives] and [primitives.types], e.g. u32 = "::comet::u32".
bool ParsePrimitives(const toml::table& table, CppBindings& bindings) {
  if (!ValidateKeys(table, {kInclude, kTypes})) return false;

  const auto* types{table[kTypes].as_table()};
  if (!types || !ParsePrimitiveInclude(table, bindings)) return false;

  for (const auto& [key, node] : *types) {
    PrimitiveType type{};
    auto value{node.value<std::string>()};

    if (!ResolvePrimitive(key.str(), type) || !value || !IsText(*value) ||
        !bindings.types.emplace(type, std::move(*value)).second) {
      return false;
    }
  }

  return bindings.types.size() == CppBindings::Standard().types.size();
}

bool ReadOptionalNativeHeader(const toml::table& table, std::string& header) {
  if (!table.contains(kInclude)) return true;

  auto value{table[kInclude].value<std::string>()};
  if (!value || !IsHeader(*value)) return false;

  header = std::move(*value);
  return true;
}

bool ParseNativeEntry(const toml::node& node, std::string_view inherited,
                      CppNativeBinding& binding) {
  std::string header{inherited};
  auto name{node.value<std::string>()};

  if (const auto* entry{node.as_table()}) {
    if (!ValidateKeys(*entry, {kName, kInclude}) ||
        !ReadOptionalNativeHeader(*entry, header)) {
      return false;
    }

    name = (*entry)[kName].value<std::string>();
  }

  if (!name || !IsText(*name) || !IsHeader(header)) return false;

  binding = {.type = std::move(*name), .include = std::move(header)};
  return true;
}

// Parse native entries, e.g. Vec3 = "::comet::math::Vec3".
bool ParseNativeEntries(const toml::table& table, std::string_view scope,
                        std::string_view inherited,
                        std::map<std::string, CppNativeBinding>& bindings) {
  for (const auto& [key, node] : table) {
    if (key.str().empty() || key.str().find('.') != std::string_view::npos) {
      return false;
    }

    CppNativeBinding binding{};
    if (!ParseNativeEntry(node, inherited, binding)) return false;

    std::string qualified{};
    qualified.reserve(scope.size() + !scope.empty() + key.str().size());
    qualified += scope;
    if (!scope.empty()) qualified += '.';
    qualified += key.str();

    if (!bindings.emplace(std::move(qualified), std::move(binding)).second) {
      return false;
    }
  }

  return true;
}

bool ParseOptionalNativeEntries(
    const toml::table& group, std::string_view key, std::string_view scope,
    std::string_view header,
    std::map<std::string, CppNativeBinding>& bindings) {
  if (!group.contains(key)) return true;

  const auto* entries{group[key].as_table()};
  return entries && ParseNativeEntries(*entries, scope, header, bindings);
}

// Parse namespace groups such as [native."comet.math"].
bool ParseNative(const toml::table& table, CppBindings& bindings) {
  for (const auto& [scope, node] : table) {
    const auto* group{node.as_table()};
    if (!group || !ValidateKeys(*group, {kInclude, kTypes, kConstants})) {
      return false;
    }

    std::string header{};
    if (!ReadOptionalNativeHeader(*group, header) ||
        !ParseOptionalNativeEntries(*group, kTypes, scope.str(), header,
                                    bindings.native_types) ||
        !ParseOptionalNativeEntries(*group, kConstants, scope.str(), header,
                                    bindings.native_constants)) {
      return false;
    }
  }

  return true;
}

bool ParseBase(const toml::table& table, CppBindings& bindings) {
  if (!ValidateKeys(table, {kTarget, kPrimitives, kNative, kReflection}) ||
      table[kTarget].value<std::string>().value_or("") != kCpp) {
    return false;
  }

  const auto* primitives{table[kPrimitives].as_table()};
  return primitives && ParsePrimitives(*primitives, bindings);
}

bool ValidateExtension(const toml::table& table) {
  return ValidateKeys(table, {kTarget, kNative}) &&
         (!table.contains(kTarget) ||
          table[kTarget].value<std::string>().value_or("") == kCpp);
}

bool ParseOptionalNative(const toml::table& table, CppBindings& bindings) {
  if (!table.contains(kNative)) return true;

  const auto* native{table[kNative].as_table()};
  return native && ParseNative(*native, bindings);
}

bool ParseOptionalReflection(const toml::table& table, CppBindings& bindings) {
  if (!table.contains(kReflection)) return true;

  const auto* reflection{table[kReflection].as_table()};
  if (!reflection || !ValidateKeys(*reflection, {kBackend}) ||
      (*reflection)[kBackend].value<std::string>().value_or("") != kComet) {
    return false;
  }

  bindings.comet_reflection = true;
  return true;
}

// Parse a base configuration or an additive native-only extension.
bool ParseTable(const toml::table& table, CppBindings& bindings,
                bool extension = false) {
  if (!(extension ? ValidateExtension(table) : ParseBase(table, bindings)) ||
      !ParseOptionalNative(table, bindings) ||
      !ParseOptionalReflection(table, bindings)) {
    return false;
  }

  for (const auto& [name, binding] : bindings.native_types) {
    if (bindings.native_constants.contains(name)) return false;
  }

  return true;
}

void FormatParseError(const toml::parse_error& exception, std::string& error) {
  const auto position{exception.source().begin};
  const auto line{std::to_string(position.line)};
  const auto column{std::to_string(position.column)};
  const auto description{exception.description()};

  error.clear();
  error.reserve(line.size() + column.size() + 3 + description.size());
  error += line;
  error += ':';
  error += column;
  error += ": ";
  error += description;
}

bool LoadBindings(std::string_view content, CppBindings& bindings,
                  std::string* error, bool extension) {
  CppBindings parsed{extension ? bindings : CppBindings{}};

  try {
    if (!ParseTable(toml::parse(content), parsed, extension)) {
      if (error) {
        *error = extension
                     ? "invalid extension schema or conflicting native binding"
                     : "invalid base schema or incomplete primitive mappings";
      }

      return false;
    }
  } catch (const toml::parse_error& exception) {
    if (error) FormatParseError(exception, *error);

    return false;
  }

  bindings = std::move(parsed);
  if (error) error->clear();

  return true;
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

bool CppBindings::Extend(std::string_view content, CppBindings& bindings,
                         std::string* error) {
  return LoadBindings(content, bindings, error, true);
}

bool CppBindings::Parse(std::string_view content, CppBindings& bindings,
                        std::string* error) {
  return LoadBindings(content, bindings, error, false);
}
}  // namespace prism
