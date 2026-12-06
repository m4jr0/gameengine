// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_STRING_TMP_TCHAR_BUFFER_H_
#define COMET_CORE_STRING_TMP_TCHAR_BUFFER_H_

#include <type_traits>

#include "comet/core/memory/allocator/allocator.h"
#include "comet/core/memory/allocator/scratch_allocator.h"
#include "comet/core/string/c_string.h"
#include "comet/core/string/tstring.h"

namespace comet {
// Borrows native input or holds a converted copy. Keep the input and buffer
// alive while using the view, and don't keep either across a scratch reset.
class TmpTCharBuffer {
 public:
  static constexpr usize kInlineCapacity{256};

  template <typename Char>
    requires(std::is_same_v<Char, schar> || std::is_same_v<Char, wchar>)
  TmpTCharBuffer(const Char* str, usize len) {
    if constexpr (std::is_same_v<Char, tchar>) {
      view_ = CTStringView{str, len};
    } else {
      auto* data{inline_data_};

      if (len >= kInlineCapacity) {
        allocator_ = &memory::GetScratchAllocator();
        data = allocator_->AllocateMany<tchar>(len + 1);
        scratch_data_ = data;
      }

      Copy(data, str, len);
      data[len] = COMET_TCHAR('\0');
      view_ = CTStringView{data, len};
    }
  }

  TmpTCharBuffer(const TmpTCharBuffer&) = delete;
  TmpTCharBuffer& operator=(const TmpTCharBuffer&) = delete;

  ~TmpTCharBuffer() {
    if (allocator_ != nullptr) {
      allocator_->Deallocate(scratch_data_);
    }
  }

  CTStringView GetView() const& noexcept { return view_; }
  CTStringView GetView() const&& = delete;

 private:
  tchar inline_data_[kInlineCapacity];
  CTStringView view_{};
  memory::Allocator* allocator_{nullptr};
  tchar* scratch_data_{nullptr};
};
}  // namespace comet

#endif  // COMET_CORE_STRING_TMP_TCHAR_BUFFER_H_
