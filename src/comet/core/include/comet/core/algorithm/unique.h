// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_ALGORITHM_UNIQUE_H_
#define COMET_CORE_ALGORITHM_UNIQUE_H_

// External. ///////////////////////////////////////////////////////////////////
#include <concepts>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/container/array.h"
#include "comet/core/essentials.h"
#include "comet/core/hash/hash.h"
#include "comet/core/memory/allocator/allocator.h"

namespace comet {
// Check a fixed table without copying keys or allocating individual buckets.
// The projection must return stable keys with matching GenerateHash and ==.
template <typename T, typename Project>
  requires requires(Project& project, const T& row) {
    { GenerateHash(project(row)) } -> std::convertible_to<HashValue>;
    { project(row) == project(row) } -> std::convertible_to<bool>;
  }
[[nodiscard]] bool HasUniqueKeys(
    const Array<T>& rows, memory::Allocator* scratch, Project project) {
  const auto count{rows.GetSize()};
  if (count < 2) return true;

  // Heads are indexed by hash bucket, next links by original row index.
  struct Link {
    usize head{kInvalidIndex};
    usize next{kInvalidIndex};
  };

  Array<Link> links{scratch};
  links.Resize(count);

  for (usize i{0}; i < count; ++i) {
    const auto& key{project(rows[i])};
    const HashValue hash{GenerateHash(key)};
    auto& head{links[hash % count].head};

    // Equal keys must land in the same bucket.
    // Walk only its earlier rows, comparing actual keys because a collision
    // need not be a match.
    for (auto j{head}; j != kInvalidIndex; j = links[j].next) {
      if (project(rows[j]) == key) return false;
    }

    // Prepend this row. Its next link preserves the previous bucket head.
    links[i].next = head;
    head = i;
  }

  return true;
}
}  // namespace comet

#endif  // COMET_CORE_ALGORITHM_UNIQUE_H_
