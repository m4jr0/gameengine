// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_SERIALIZATION_ARCHIVE_H_
#define COMET_CORE_SERIALIZATION_ARCHIVE_H_

#include <cstring>
#include <limits>

#include "comet/core/essentials.h"

namespace comet {
namespace serialization {
enum class ArchiveError {
  None,
  InvalidBuffer,
  OutOfBounds,
  Overflow,
  InvalidValue
};

class Archive {
 public:
  [[nodiscard]] ArchiveError GetError() const noexcept { return error_; }
  [[nodiscard]] bool IsValid() const noexcept {
    return error_ == ArchiveError::None;
  }
  [[nodiscard]] usize GetOffset() const noexcept { return offset_; }

  bool Fail(ArchiveError error) noexcept {
    if (IsValid()) error_ = error;
    return false;
  }

 protected:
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
    if (size != 0) std::memmove(data_ + offset, data, size);
    return true;
  }

 private:
  u8* data_{nullptr};
  usize size_{0};
};

class BinaryReader : public Archive {
 public:
  BinaryReader(const u8* data, usize size) noexcept : data_{data}, size_{size} {
    if (data == nullptr && size != 0) Fail(ArchiveError::InvalidBuffer);
  }

  [[nodiscard]] usize GetRemainingSize() const noexcept {
    return size_ - GetOffset();
  }

  bool ReadBytes(void* data, usize size) noexcept {
    if (!IsValid()) return false;
    if (size != 0 && data == nullptr) return Fail(ArchiveError::InvalidBuffer);
    const auto offset{GetOffset()};
    if (!Advance(size, size_)) return false;
    if (size != 0) std::memmove(data, data_ + offset, size);
    return true;
  }

 private:
  const u8* data_{nullptr};
  usize size_{0};
};

class SizeArchive : public Archive {
 public:
  bool WriteBytes(const void*, usize size) noexcept {
    if (!IsValid()) return false;
    constexpr auto kMaxSize{std::numeric_limits<usize>::max()};
    if (size > kMaxSize - GetOffset()) return Fail(ArchiveError::Overflow);
    return Advance(size, kMaxSize);
  }
};
}  // namespace serialization
}  // namespace comet

#endif  // COMET_CORE_SERIALIZATION_ARCHIVE_H_
