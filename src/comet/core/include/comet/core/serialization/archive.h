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
    COMET_ASSERT(offset_ <= capacity, "Archive::Advance",
                 "offset exceeds capacity");
    if (offset_ > capacity || size > capacity - offset_) {
      return Fail(ArchiveError::OutOfBounds);
    }

    offset_ += size;
    return true;
  }

 private:
  usize offset_{0};
  ArchiveError error_{ArchiveError::None};
};

class BinaryWriter : public Archive {
 public:
  BinaryWriter(u8* data, usize size) noexcept;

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
               usize depth_limit = 128) noexcept;

  [[nodiscard]] usize GetRemainingSize() const noexcept {
    const auto offset{GetOffset()};
    COMET_ASSERT(offset <= size_, "BinaryReader::GetRemainingSize",
                 "offset exceeds buffer size");
    return size_ - offset;
  }

  [[nodiscard]] usize GetRemainingStorage() const noexcept {
    return allocation_budget_;
  }
  [[nodiscard]] usize GetRemainingElements() const noexcept {
    return element_budget_;
  }

  [[nodiscard]] memory::Allocator* GetAllocator() const noexcept {
    return allocator_;
  }

 private:
  template <typename T>
  friend bool Deserialize(BinaryReader& archive, T& value);

  template <bool kEnabled>
  class DepthGuard {
   public:
    explicit DepthGuard(BinaryReader& archive) noexcept : archive_{archive} {
      if constexpr (kEnabled) entered_ = archive_.EnterValue();
    }

    DepthGuard(const DepthGuard&) = delete;
    DepthGuard& operator=(const DepthGuard&) = delete;

    ~DepthGuard() {
      if constexpr (kEnabled) {
        if (entered_) archive_.LeaveValue();
      }
    }

    [[nodiscard]] bool IsValid() const noexcept {
      return !kEnabled || entered_;
    }

   private:
    BinaryReader& archive_;
    bool entered_{false};
  };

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
  // Per-collection bound, independent of the cumulative element budget.
  void SetCollectionLimit(usize limit) noexcept {
    SetCollectionLimit(limit, limit);
  }

  void SetCollectionLimit(usize limit, usize byte_limit) noexcept {
    collection_limit_ = limit;
    byte_collection_limit_ = byte_limit;
  }

  bool ClaimCollection(usize count, usize element_size) noexcept;

  bool ClaimStorage(usize count, usize element_size) noexcept;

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
  usize collection_limit_{kUSizeMax};
  usize byte_collection_limit_{kUSizeMax};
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
