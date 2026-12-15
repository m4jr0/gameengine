// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_SERIALIZATION_ARCHIVE_H_
#define COMET_CORE_SERIALIZATION_ARCHIVE_H_

#include "comet/core/essentials.h"
#include "comet/core/memory/memory_utils.h"

namespace comet {
namespace memory {
class Allocator;
}  // namespace memory

namespace serialization {
enum class ArchiveError {
  None,
  InvalidBuffer,
  OutOfBounds,
  Overflow,
  InvalidValue,
  MissingAllocator,
  LimitExceeded,
  TrailingBytes
};

class Archive {
 public:
  Archive(const Archive&) = delete;
  Archive& operator=(const Archive&) = delete;

  [[nodiscard]] ArchiveError GetError() const noexcept { return error_; }

  [[nodiscard]] bool IsValid() const noexcept {
    return error_ == ArchiveError::None;
  }

  [[nodiscard]] usize GetOffset() const noexcept { return offset_; }

  bool Fail(ArchiveError error) noexcept {
    if (IsValid()) {
      error_ = error == ArchiveError::None ? ArchiveError::InvalidValue : error;
    }

    return false;
  }

 protected:
  Archive() = default;

  bool Advance(usize size, usize capacity) noexcept {
    if (!IsValid()) return false;
    if (size > capacity - offset_) return Fail(ArchiveError::OutOfBounds);

    offset_ += size;
    return true;
  }

 private:
  usize offset_{0};
  ArchiveError error_{ArchiveError::None};
};

class BinaryWriter : public Archive {
 public:
  BinaryWriter(u8* data, usize size) noexcept : data_{data}, size_{size} {
    if (data == nullptr && size != 0) Fail(ArchiveError::InvalidBuffer);
  }

  bool WriteBytes(const void* data, usize size) noexcept {
    if (!IsValid()) return false;
    if (size != 0 && data == nullptr) return Fail(ArchiveError::InvalidBuffer);

    const auto offset{GetOffset()};

    if (!Advance(size, size_)) return false;
    if (size != 0) memory::MoveMemory(data_ + offset, data, size);

    return true;
  }

 private:
  u8* data_{nullptr};
  usize size_{0};
};

class BinaryReader : public Archive {
 public:
  BinaryReader(const u8* data, usize size,
               memory::Allocator* allocator = nullptr,
               usize allocation_budget = 0, usize element_budget = 0,
               usize depth_limit = 128) noexcept
      : data_{data},
        size_{size},
        allocator_{allocator},
        allocation_budget_{allocation_budget},
        element_budget_{element_budget},
        depth_limit_{depth_limit} {
    if (data == nullptr && size != 0) Fail(ArchiveError::InvalidBuffer);
  }

  [[nodiscard]] usize GetRemainingSize() const noexcept {
    return size_ - GetOffset();
  }

  [[nodiscard]] memory::Allocator* GetAllocator() const noexcept {
    return allocator_;
  }

 private:
  template <typename T>
  friend bool Deserialize(BinaryReader& archive, T& value);

  bool EnterValue() noexcept {
    if (!IsValid()) return false;
    if (depth_ >= depth_limit_) return Fail(ArchiveError::LimitExceeded);

    ++depth_;
    return true;
  }

  void LeaveValue() noexcept {
    COMET_ASSERT(depth_ > 0, "BinaryReader::LeaveValue", "invalid depth");
    --depth_;
  }

 public:
  bool ClaimCollection(usize count, usize element_size) noexcept {
    if (!IsValid()) return false;
    if (element_size == 0) return Fail(ArchiveError::InvalidValue);

    if (count > element_budget_ || count > allocation_budget_ / element_size) {
      return Fail(ArchiveError::LimitExceeded);
    }

    element_budget_ -= count;
    allocation_budget_ -= count * element_size;
    return true;
  }

  bool ClaimStorage(usize count, usize element_size) noexcept {
    if (!IsValid()) return false;
    if (element_size == 0) return Fail(ArchiveError::InvalidValue);

    if (count > allocation_budget_ / element_size) {
      return Fail(ArchiveError::LimitExceeded);
    }

    allocation_budget_ -= count * element_size;
    return true;
  }

  bool ReadView(const u8*& data, usize size) noexcept {
    const auto offset{GetOffset()};

    if (!Advance(size, size_)) return false;

    data = size == 0 ? nullptr : data_ + offset;
    return true;
  }

  bool ReadBytes(void* data, usize size) noexcept {
    if (!IsValid()) return false;
    if (size != 0 && data == nullptr) return Fail(ArchiveError::InvalidBuffer);

    const auto offset{GetOffset()};

    if (!Advance(size, size_)) return false;
    if (size != 0) memory::MoveMemory(data, data_ + offset, size);

    return true;
  }

 private:
  const u8* data_{nullptr};
  usize size_{0};
  memory::Allocator* allocator_{nullptr};
  usize allocation_budget_{0};
  usize element_budget_{0};
  usize depth_limit_{128};
  usize depth_{0};
};

class SizeArchive : public Archive {
 public:
  SizeArchive() = default;

  bool WriteBytes(const void*, usize size) noexcept {
    if (!IsValid()) return false;

    if (size > kUSizeMax - GetOffset()) return Fail(ArchiveError::Overflow);

    return Advance(size, kUSizeMax);
  }
};
}  // namespace serialization
}  // namespace comet

#endif  // COMET_CORE_SERIALIZATION_ARCHIVE_H_
