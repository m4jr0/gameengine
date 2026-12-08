// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_REFLECTION_PROPERTY_H_
#define COMET_CORE_REFLECTION_PROPERTY_H_

// External. ///////////////////////////////////////////////////////////////////
#include <type_traits>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"

namespace comet {
namespace reflection {
template <typename ObjectType, typename PropertyType>
struct Property {
  using Object = ObjectType;
  using Value = PropertyType;

  const schar* name{nullptr};
  PropertyType ObjectType::* member{nullptr};
};

template <typename T>
struct IsProperty : std::false_type {};

template <typename ObjectType, typename PropertyType>
struct IsProperty<Property<ObjectType, PropertyType>> : std::true_type {};

template <typename T>
concept PropertyDescriptor = IsProperty<std::remove_cvref_t<T>>::value;

template <typename ObjectType, typename PropertyType>
constexpr auto MakeProperty(const schar* name,
                            PropertyType ObjectType::* member) {
  return Property<ObjectType, PropertyType>(name, member);
}
}  // namespace reflection
}  // namespace comet

#endif  // COMET_CORE_REFLECTION_PROPERTY_H_
