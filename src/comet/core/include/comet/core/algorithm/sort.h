// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_ALGORITHM_SORT_H_
#define COMET_CORE_ALGORITHM_SORT_H_

#include "comet/core/algorithm/comparator.h"
#include "comet/core/algorithm/inplace_merge.h"
#include "comet/core/algorithm/iterator_utils.h"
#include "comet/core/essentials.h"

namespace comet {
template <typename Iterator, typename Comparer = Less>
void Sort(Iterator begin, Iterator end, memory::Allocator* allocator,
          Comparer comparer = Comparer{}) {
  if (Distance(begin, end) <= 1) {
    return;
  }

  Iterator middle{begin};
  Advance(middle, Distance(begin, end) / 2);

  Sort(begin, middle, allocator, comparer);
  Sort(middle, end, allocator, comparer);

  InplaceMerge(begin, middle, end, allocator, comparer);
}
}  // namespace comet

#endif  // COMET_CORE_ALGORITHM_SORT_H_
