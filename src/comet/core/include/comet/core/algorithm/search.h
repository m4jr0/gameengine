// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_ALGORITHM_SEARCH_H_
#define COMET_CORE_ALGORITHM_SEARCH_H_

#include "comet/core/algorithm/comparator.h"
#include "comet/core/container/array.h"
#include "comet/core/essentials.h"

namespace comet {
// First element not less than key, or the size of the sorted array.
template <typename T, typename Key, typename Comparer = Less>
[[nodiscard]] usize LowerBoundIndex(
    const Array<T>& values, const Key& key, Comparer less = Comparer{}) {
  usize first{0};
  usize last{values.GetSize()};

  while (first < last) {
    const auto mid{first + (last - first) / 2};
    if (less(values[mid], key)) {
      first = mid + 1;
    } else {
      last = mid;
    }
  }

  return first;
}
}  // namespace comet

#endif  // COMET_CORE_ALGORITHM_SEARCH_H_
