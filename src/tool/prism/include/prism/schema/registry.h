// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SCHEMA_REGISTRY_H_
#define PRISM_SCHEMA_REGISTRY_H_

// External. ///////////////////////////////////////////////////////////////////
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/constraints.h"
#include "prism/semantic/metadata.h"
#include "prism/semantic/property_authoring.h"
#include "prism/semantic/symbol.h"

namespace prism {
namespace schema {
struct Source {
  std::string_view name{};
  std::string_view json{};
};

struct Type;

struct TypeReference {
  const Type* definition{nullptr};
  std::vector<TypeReference> arguments{};
  // Only integer generic arguments carry a value.
  std::optional<std::variant<std::int64_t, std::uint64_t>> value{};
};

struct Constant {
  std::string name{};
  const Type* type{nullptr};
};

using Signature = std::vector<PrimitiveType>;

struct Constructor {
  Signature parameter_types{};
  std::vector<PrimitiveValue> arguments{};
};

using Default =
    std::variant<std::monostate, PrimitiveValue, const Constant*, Constructor>;

struct Property {
  std::string name{};
  TypeReference type{};
  Default default_value{};
  PropertyConstraints constraints{};
  std::vector<PropertyRelation> relations{};
  PropertyAuthoring authoring{};
  Metadata metadata{};

  [[nodiscard]] const std::string& GetAuthoredName() const noexcept {
    return authoring.alias.empty() ? name : authoring.alias;
  }
};

enum class Kind { Primitive, External, Structure, Enum };

struct Type {
  Metadata metadata{};
  std::string name{};
  Kind kind{Kind::Structure};
  unsigned format_version{0};
  std::optional<PrimitiveType> primitive{};
  std::vector<GenericParameter> parameters{};
  std::vector<Signature> constructors{};
  std::vector<Property> properties{};
  bool is_sized{false};
  std::optional<Components> components{};
  std::optional<Enumeration> enumeration{};

  [[nodiscard]] const Property* FindProperty(std::string_view name) const;
};

// Owns all resolved references. A successful Load replaces the entire registry.
// Source buffers only need to live for the duration of the call.
class Registry {
 public:
  Registry() = default;
  Registry(const Registry&) = delete;
  Registry& operator=(const Registry&) = delete;

  [[nodiscard]] bool Load(std::span<const Source> sources, std::string& error);
  [[nodiscard]] const Type* FindType(std::string_view name) const;
  [[nodiscard]] const Constant* FindConstant(std::string_view name) const;
  [[nodiscard]] const auto& Types() const { return types_; }
  [[nodiscard]] const auto& Constants() const { return constants_; }

 private:
  friend class Loader;
  std::map<std::string, Type, std::less<>> types_{};
  std::map<std::string, Constant, std::less<>> constants_{};
};
}  // namespace schema
}  // namespace prism

#endif  // PRISM_SCHEMA_REGISTRY_H_
