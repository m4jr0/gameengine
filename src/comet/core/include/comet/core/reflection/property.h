// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_REFLECTION_PROPERTY_H_
#define COMET_CORE_REFLECTION_PROPERTY_H_

#include "comet/core/essentials.h"
#include "comet/core/type_trait.h"

namespace comet {
namespace reflection {
struct PropertyAuthoring {
  const schar* alias{nullptr};
  bool is_required{false};
};

// Flag masks share primitive storage. Preserve the bit enum for readers
// without adding a field to the record or its descriptor.
template <
    typename ObjectType, typename PropertyType, typename FlagBitsType = void>
struct Property {
  using FlagBits = FlagBitsType;
  using Object = ObjectType;
  using Value = PropertyType;

  const schar* name{nullptr};
  PropertyType ObjectType::* member{nullptr};
  PropertyAuthoring authoring{};

  [[nodiscard]] constexpr const schar* GetAuthoredName() const noexcept {
    return authoring.alias == nullptr ? name : authoring.alias;
  }
};

template <typename T>
struct IsProperty : false_type {};

template <typename ObjectType, typename PropertyType, typename FlagBits>
struct IsProperty<Property<ObjectType, PropertyType, FlagBits>> : true_type {};

template <typename T>
concept PropertyDescriptor = IsProperty<remove_cvref_t<T>>::value;

template <typename ObjectType, typename PropertyType>
[[nodiscard]] constexpr auto GenerateProperty(
    const schar* name, PropertyType ObjectType::* member,
    PropertyAuthoring authoring = {}) {
  return Property<ObjectType, PropertyType>{name, member, authoring};
}

template <typename FlagBits, typename ObjectType, typename PropertyType>
[[nodiscard]] constexpr auto GenerateFlagProperty(
    const schar* name, PropertyType ObjectType::* member,
    PropertyAuthoring authoring = {}) {
  static_assert(is_same_v<underlying_type_t<FlagBits>, PropertyType>);
  return Property<ObjectType, PropertyType, FlagBits>{name, member, authoring};
}
}  // namespace reflection
}  // namespace comet

#endif  // COMET_CORE_REFLECTION_PROPERTY_H_
