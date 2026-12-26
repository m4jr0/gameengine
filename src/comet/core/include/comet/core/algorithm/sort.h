// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_ALGORITHM_SORT_H_
#define COMET_CORE_ALGORITHM_SORT_H_

#include "comet/core/algorithm/comparator.h"
#include "comet/core/algorithm/inplace_merge.h"
#include "comet/core/algorithm/iterator_utils.h"
#include "comet/core/container/array.h"
#include "comet/core/essentials.h"
#include "comet/core/memory/allocator/scratch_allocator.h"

namespace comet {
namespace internal {
template <typename Iterator, typename Comparer>
void SortWithScratch(
    Iterator begin, Iterator end, usize count,
    Array<typename std::iterator_traits<Iterator>::value_type>& scratch,
    Comparer comparer) {
  if (count <= 1) {
    return;
  }

  const auto left_count{count / 2};
  Iterator middle{begin};
  Advance(middle, left_count);

  SortWithScratch(begin, middle, left_count, scratch, comparer);
  SortWithScratch(middle, end, count - left_count, scratch, comparer);

  MergeWithScratch(begin, middle, end, scratch, comparer);
}
}  // namespace internal

template <typename Iterator, typename Comparer = Less>
void Sort(Iterator begin, Iterator end, Comparer comparer = Comparer{}) {
  const auto count{Distance(begin, end)};

  if (count <= 1) {
    return;
  }

  Array<typename std::iterator_traits<Iterator>::value_type> scratch{
      &memory::GetScratchAllocator()};
  scratch.Reserve(count);
  internal::SortWithScratch(begin, end, count, scratch, comparer);
}

template <typename T, typename Comparer = Less>
void Sort(Array<T>& values, Comparer comparer = Comparer{}) {
  if (values.GetSize() < 2) return;
  Sort(values.GetData(), values.GetData() + values.GetSize(), comparer);
}
}  // namespace comet

#endif  // COMET_CORE_ALGORITHM_SORT_H_
