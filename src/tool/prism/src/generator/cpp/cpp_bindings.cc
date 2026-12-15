// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <initializer_list>
#include <utility>

#include "toml++/toml.hpp"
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
    bool found{false};

    for (const auto allowed : keys) {
      if (key.str() == allowed) {
        found = true;
        break;
      }
    }

    if (!found) return false;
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

// Parse [primitives] and [primitives.types], e.g. u32 = "::comet::u32".
bool ParsePrimitives(const toml::table& table, CppBindings& bindings) {
  if (!ValidateKeys(table, {kInclude, kTypes})) return false;

  const auto* types{table[kTypes].as_table()};
  if (!types) return false;

  if (table.contains(kInclude)) {
    const auto header{table[kInclude].value<std::string>()};
    if (!header || !IsText(*header)) return false;

    if (header->starts_with('<') && header->ends_with('>')) {
      if (!IsHeader(std::string_view{*header}.substr(1, header->size() - 2)))
        return false;
      bindings.includes.push_back(*header);
    } else {
      if (!IsHeader(*header)) return false;

      bindings.includes.push_back("\"" + *header + "\"");
    }
  }

  for (const auto& [key, node] : *types) {
    PrimitiveType type{};
    const auto value{node.value<std::string>()};

    if (!ResolvePrimitive(key.str(), type) || !value || !IsText(*value) ||
        !bindings.types.emplace(type, *value).second) {
      return false;
    }
  }

  return bindings.types.size() == CppBindings::Standard().types.size();
}

// Parse native entries, e.g. Vec3 = "::comet::math::Vec3".
bool ParseNativeEntries(const toml::table& table, std::string_view scope,
                        std::string_view inherited,
                        std::map<std::string, CppNativeBinding>& bindings) {
  for (const auto& [key, node] : table) {
    std::string header{inherited};
    auto name{node.value<std::string>()};

    if (const auto* entry{node.as_table()}) {
      if (!ValidateKeys(*entry, {kName, kInclude})) return false;
      name = (*entry)[kName].value<std::string>();

      if (entry->contains(kInclude)) {
        const auto value{(*entry)[kInclude].value<std::string>()};
        if (!value) return false;
        header = *value;
      }
    }

    if (!name || !IsText(*name) || !IsHeader(header) || key.str().empty() ||
        key.str().find('.') != std::string_view::npos) {
      return false;
    }

    std::string qualified{scope};
    if (!qualified.empty()) qualified += '.';
    qualified += key.str();

    if (!bindings
             .emplace(std::move(qualified),
                      CppNativeBinding{
                          .type = *name,
                          .include = header,
                      })
             .second) {
      return false;
    }
  }

  return true;
}

// Parse namespace groups such as [native."comet.math"].
bool ParseNative(const toml::table& table, CppBindings& bindings) {
  for (const auto& [scope, node] : table) {
    const auto* group{node.as_table()};

    if (!group || !ValidateKeys(*group, {kInclude, kTypes, kConstants})) {
      return false;
    }

    std::string header{};

    if (group->contains(kInclude)) {
      const auto value{(*group)[kInclude].value<std::string>()};
      if (!value || !IsHeader(*value)) return false;
      header = *value;
    }

    if (group->contains(kTypes)) {
      const auto* types{(*group)[kTypes].as_table()};
      if (!types || !ParseNativeEntries(*types, scope.str(), header,
                                        bindings.native_types)) {
        return false;
      }
    }

    if (group->contains(kConstants)) {
      const auto* constants{(*group)[kConstants].as_table()};

      if (!constants || !ParseNativeEntries(*constants, scope.str(), header,
                                            bindings.native_constants)) {
        return false;
      }
    }
  }

  return true;
}

// Parse a base configuration or an additive native-only extension.
bool ParseTable(const toml::table& table, CppBindings& bindings,
                bool extension = false) {
  if (extension) {
    if (!ValidateKeys(table, {kTarget, kNative}) ||
        (table.contains(kTarget) &&
         table[kTarget].value<std::string>().value_or("") != kCpp)) {
      return false;
    }
  } else {
    if (!ValidateKeys(table, {kTarget, kPrimitives, kNative, kReflection}) ||
        table[kTarget].value<std::string>().value_or("") != kCpp) {
      return false;
    }

    const auto* primitives{table[kPrimitives].as_table()};
    if (!primitives || !ParsePrimitives(*primitives, bindings)) return false;
  }

  if (table.contains(kNative)) {
    const auto* native{table[kNative].as_table()};
    if (!native || !ParseNative(*native, bindings)) return false;
  }

  if (table.contains(kReflection)) {
    const auto* reflection{table[kReflection].as_table()};

    if (!reflection || !ValidateKeys(*reflection, {kBackend}) ||
        (*reflection)[kBackend].value<std::string>().value_or("") != kComet) {
      return false;
    }

    bindings.comet_reflection = true;
  }

  for (const auto& [name, binding] : bindings.native_types) {
    if (bindings.native_constants.contains(name)) return false;
  }

  return true;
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
    if (error) {
      const auto position{exception.source().begin};
      *error = std::to_string(position.line) + ":" +
               std::to_string(position.column) + ": " +
               std::string{exception.description()};
    }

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
