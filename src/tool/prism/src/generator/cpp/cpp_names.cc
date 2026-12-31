// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "cpp_names.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <iterator>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/ascii.h"

namespace prism {
namespace cpp_detail {
namespace {
std::string QualifiedName(
    std::string_view type_name,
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

std::string GenerateFlagBitsName(std::string_view name) {
  constexpr std::string_view suffix{"Flags"};
  if (name.ends_with(suffix)) name.remove_suffix(suffix.size());
  return std::string{name}.append("FlagBits");
}

std::string GenerateQualifiedFlagBitsName(const DeclaredType& type) {
  std::string name{"::"};

  for (const auto& segment : type.namespace_segments) {
    name.append(segment).append("::");
  }

  return name.append(GenerateFlagBitsName(type.name));
}

bool IsCppIdentifier(std::string_view name) {
  if (!ascii::IsIdentifier(name) ||
      name.front() == '_' ||
      name.find("__") != std::string_view::npos) {
    return false;
  }

  constexpr std::string_view reserved[]{
      "alignas",       "alignof",     "and",
      "and_eq",        "asm",         "auto",
      "bitand",        "bitor",       "bool",
      "break",         "case",        "catch",
      "char",          "char8_t",     "char16_t",
      "char32_t",      "class",       "compl",
      "concept",       "const",       "consteval",
      "constexpr",     "constinit",   "const_cast",
      "continue",      "co_await",    "co_return",
      "co_yield",      "decltype",    "default",
      "delete",        "do",          "double",
      "dynamic_cast",  "else",        "enum",
      "explicit",      "export",      "extern",
      "false",         "float",       "for",
      "friend",        "goto",        "if",
      "inline",        "int",         "long",
      "mutable",       "namespace",   "new",
      "noexcept",      "not",         "not_eq",
      "nullptr",       "operator",    "or",
      "or_eq",         "private",     "protected",
      "public",        "register",    "reinterpret_cast",
      "requires",      "return",      "short",
      "signed",        "sizeof",      "static",
      "static_assert", "static_cast", "struct",
      "switch",        "template",    "this",
      "thread_local",  "throw",       "true",
      "try",           "typedef",     "typeid",
      "typename",      "union",       "unsigned",
      "using",         "virtual",     "void",
      "volatile",      "wchar_t",     "while",
      "xor",           "xor_eq",      "import",
      "module",        "std"};

  return std::ranges::find(reserved, name) == std::end(reserved);
}
}  // namespace cpp_detail
}  // namespace prism
