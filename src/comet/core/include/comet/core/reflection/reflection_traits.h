// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_REFLECTION_REFLECTION_TRAITS_H_
#define COMET_CORE_REFLECTION_REFLECTION_TRAITS_H_

#include "comet/core/essentials.h"
#include "comet/core/reflection/property_collection.h"

namespace comet {
namespace reflection {
template <typename T>
struct ReflectionTraits {};

template <typename T>
concept Reflected = requires {
  { ReflectionTraits<T>::GetProperties() } -> PropertyCollection<T>;
};

template <typename T>
constexpr bool IsReflected() {
  return Reflected<T>;
}
}  // namespace reflection
}  // namespace comet

#endif  // COMET_CORE_REFLECTION_REFLECTION_TRAITS_H_
