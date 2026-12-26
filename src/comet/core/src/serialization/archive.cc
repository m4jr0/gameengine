// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_core_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/core/serialization/archive.h"
////////////////////////////////////////////////////////////////////////////////

namespace comet {
namespace serialization {
BinaryWriter::BinaryWriter(u8* data, usize size) noexcept : data_{data}, size_{size} {
  if (data == nullptr && size != 0) Fail(ArchiveError::InvalidBuffer);
}

BinaryReader::BinaryReader(const u8* data, usize size,
             memory::Allocator* allocator,
             usize allocation_budget, usize element_budget,
             usize depth_limit) noexcept
    : data_{data},
      size_{size},
      allocator_{allocator},
      allocation_budget_{allocation_budget},
      element_budget_{element_budget},
      depth_limit_{depth_limit} {
  if (data == nullptr && size != 0) Fail(ArchiveError::InvalidBuffer);
}

bool BinaryReader::ClaimCollection(usize count, usize element_size) noexcept {
  if (!IsValid()) return false;
  if (element_size == 0) return Fail(ArchiveError::InvalidValue);

  const auto limit{element_size == 1 ? byte_collection_limit_ : collection_limit_};
  if (count > limit || count > element_budget_ ||
      count > allocation_budget_ / element_size) {
    return Fail(ArchiveError::LimitExceeded);
  }

  element_budget_ -= count;
  allocation_budget_ -= count * element_size;
  return true;
}

bool BinaryReader::ClaimStorage(usize count, usize element_size) noexcept {
  if (!IsValid()) return false;
  if (element_size == 0) return Fail(ArchiveError::InvalidValue);

  if (count > allocation_budget_ / element_size) {
    return Fail(ArchiveError::LimitExceeded);
  }

  allocation_budget_ -= count * element_size;
  return true;
}
}  // namespace serialization
}  // namespace comet
