// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/animation/animation_id.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/allocator/allocator.h"
#include "comet/core/memory/allocator/scratch_allocator.h"
#include "comet/core/string/c_string.h"

namespace comet {
namespace animation {
namespace {
class QualifiedNameBuffer {
 public:
  QualifiedNameBuffer(usize capacity, memory::Allocator* scratch)
      : data_{inline_data_} {
    if (capacity > kInlineCapacity_) {
      allocator_ = scratch ? scratch : &memory::GetScratchAllocator();
      data_ = allocator_->AllocateMany<tchar>(capacity);
    }
  }

  QualifiedNameBuffer(const QualifiedNameBuffer&) = delete;
  QualifiedNameBuffer& operator=(const QualifiedNameBuffer&) = delete;

  ~QualifiedNameBuffer() {
    if (allocator_ != nullptr) {
      allocator_->Deallocate(data_);
    }
  }

  tchar* GetData() const { return data_; }

 private:
  static constexpr usize kInlineCapacity_{512};
  tchar inline_data_[kInlineCapacity_];
  tchar* data_{nullptr};
  memory::Allocator* allocator_{nullptr};
};

template <typename Char>
AnimationClipId GenerateClipId(
    CTStringView file_path, const Char* animation_name, usize name_length,
    memory::Allocator* scratch) {
  COMET_ASSERT(!file_path.IsEmpty(),
               "animation_id::GenerateQualifiedAnimationClipId",
               "animation file path is empty");

  const auto path_length{file_path.GetLength()};
  const auto length{path_length + 1 + name_length};
  QualifiedNameBuffer buffer{length + 1, scratch};
  auto* qualified_name{buffer.GetData()};

  Copy(qualified_name, file_path.GetCTStr(), path_length);
  qualified_name[path_length] = COMET_TCHAR('|');
  Copy(qualified_name, animation_name, name_length, path_length + 1);
  qualified_name[length] = COMET_TCHAR('\0');

  return GenerateAnimationClipId(CTStringView{qualified_name});
}
}  // namespace

AnimationClipId GenerateQualifiedAnimationClipId(
    CTStringView file_path, const schar* animation_name) {
  COMET_ASSERT(
      animation_name != nullptr,
      "animation_id::GenerateQualifiedAnimationClipId",
      "animation name is null");
  return GenerateClipId(
      file_path, animation_name, GetLength(animation_name), nullptr);
}

AnimationClipId GenerateQualifiedAnimationClipId(
    CTStringView file_path, CTStringView animation_name,
    memory::Allocator* scratch_allocator) {
  return GenerateClipId(
      file_path, animation_name.GetCTStr(), animation_name.GetLength(),
      scratch_allocator);
}

AnimationClipId GenerateAnimationClipId(const schar* qualified_name) {
  COMET_ASSERT(qualified_name != nullptr,
               "animation_id::GenerateAnimationClipId",
               "animation qualified name is null");
  return AnimationClipId{COMET_STRING_ID(qualified_name)};
}

AnimationClipId GenerateAnimationClipId(const wchar* qualified_name) {
  COMET_ASSERT(qualified_name != nullptr,
               "animation_id::GenerateAnimationClipId",
               "animation qualified name is null");
  return AnimationClipId{COMET_STRING_ID(qualified_name)};
}

AnimationClipId GenerateAnimationClipId(CTStringView qualified_name) {
  COMET_ASSERT(!qualified_name.IsEmpty(),
               "animation_id::GenerateAnimationClipId",
               "animation qualified name is empty");
  return AnimationClipId{COMET_STRING_ID(qualified_name)};
}
}  // namespace animation
}  // namespace comet
