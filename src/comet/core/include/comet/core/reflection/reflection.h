// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_REFLECTION_REFLECTION_H_
#define COMET_CORE_REFLECTION_REFLECTION_H_

#include "comet/core/essentials.h"
#include "comet/core/reflection/reflection_traits.h"

namespace comet {
namespace reflection {
template <Reflected T, typename Callback>
constexpr void ForEachProperty(Callback&& callback) {
  constexpr auto properties{ReflectionTraits<T>::GetProperties()};

  properties.Apply([&callback](const auto&... property) {
    (static_cast<void>(callback(property)), ...);
  });
}

// Stop at the first failed predicate.
// An empty collection passes.
template <Reflected T, typename Predicate>
[[nodiscard]] constexpr bool CheckAllProperties(Predicate&& predicate) {
  constexpr auto properties{ReflectionTraits<T>::GetProperties()};
  return properties.Apply([&predicate](const auto&... property) {
    return (static_cast<bool>(predicate(property)) && ...);
  });
}

// Resolve a C++ member even when its authored name differs.
template <Reflected T, typename Value>
[[nodiscard]] constexpr const schar* FindAuthoredName(Value T::* member) {
  const schar* name{nullptr};
  // Stop visiting as soon as the matching descriptor supplies the name.
  static_cast<void>(CheckAllProperties<T>([&](const auto& property) {
    if constexpr (requires { property.member == member; }) {
      if (property.member == member) {
        name = property.GetAuthoredName();
        return false;
      }
    }

    return true;
  }));

  return name;
}
}  // namespace reflection
}  // namespace comet

#endif  // COMET_CORE_REFLECTION_REFLECTION_H_
