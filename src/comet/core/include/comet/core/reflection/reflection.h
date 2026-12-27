// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_REFLECTION_REFLECTION_H_
#define COMET_CORE_REFLECTION_REFLECTION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <tuple>  // >:3 Use my own.
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/core/reflection/reflection_traits.h"

namespace comet {
namespace reflection {
template <Reflected T, typename Callback>
constexpr void ForEachProperty(Callback&& callback) {
  constexpr auto properties{ReflectionTraits<T>::GetProperties()};

  std::apply(
      [&callback](const auto&... property) {
        (static_cast<void>(callback(property)), ...);
      },
      properties);
}
// Stop at the first failed predicate, even if later properties would pass.
template <Reflected T, typename Predicate>
[[nodiscard]] constexpr bool AllProperties(Predicate&& predicate) {
  constexpr auto properties{ReflectionTraits<T>::GetProperties()};
  return std::apply(
      [&predicate](const auto&... property) {
        return (static_cast<bool>(predicate(property)) && ...);
      },
      properties);
}
}  // namespace reflection
}  // namespace comet

#endif  // COMET_CORE_REFLECTION_REFLECTION_H_
