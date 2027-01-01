// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_STRING_TSTRING_H_
#define COMET_CORE_STRING_TSTRING_H_

// External. ///////////////////////////////////////////////////////////////////
#include <ostream>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/container/c_array.h"
#include "comet/core/essentials.h"
#include "comet/core/hash/hash.h"
#include "comet/core/string/c_string.h"
#include "comet/core/string/unicode.h"

namespace comet {
namespace internal {
[[nodiscard]] const tchar* CharToStrInPlace(tchar c) noexcept;
}  // namespace internal

// Override the default allocator on this thread.
void AttachTStringAllocator(memory::Allocator* allocator);

// Detaching does not rebind existing strings.
// Their backing storage must outlive the strings using it.
void DetachTStringAllocator();

const auto kSSOCapacityThreshold{15};

class CTStringView;

class TString {
 public:
  TString() = default;

  // Borrow the allocator for the lifetime of the string, including SSO.
  // Pass nullptr to select the thread-local or default allocator on growth.
  [[nodiscard]] static TString WithAllocator(memory::Allocator* allocator) {
    TString value{};
    value.allocator_ = allocator;
    return value;
  }

  template <typename TChar>
  TString(const TChar* str, usize length) {
    ReserveStorage(length);
    length_ = length;
    Copy(GetTStr(), str, length_);
    GetTStr()[length_] = COMET_TCHAR('\0');
  }

  template <typename TChar>
  explicit TString(TChar c) : TString{&c, 1} {}

  template <typename TChar>
  explicit TString(const TChar* str) : TString{str, comet::GetLength(str)} {}

  template <typename TChar>
  TString(usize length, TChar c) {
    ReserveStorage(length);
    length_ = length;

    for (usize i = 0; i < length_; ++i) {
      GetTStr()[i] = static_cast<tchar>(c);
    }

    GetTStr()[length_] = COMET_TCHAR('\0');
  }

#ifdef COMET_WIDE_TCHAR
  TString(std::string_view str);
#else
  TString(std::wstring_view str);
#endif  // COMET_WIDE_TCHAR

  TString(const TString& other);
  TString(const TString& other, usize pos, usize length = kInvalidIndex);

  template <typename TChar>
  TString(const TChar* start, const TChar* end)
      : TString{start, static_cast<usize>(end - start)} {}

  TString(TString&& other) noexcept;
  TString& operator=(const TString& other);
  TString& operator=(const CTStringView& other);
  TString& operator=(const tchar* other);
  TString& operator=(TString&& other) noexcept;
  ~TString();

  void Release();

  void Reserve(usize capacity);
  void TrimCapacity();
  void Resize(usize length);
  void Clear();

  template <typename TChar>
  TString& Append(usize length, TChar c) {
    const usize new_length{length_ + length};

    if (new_length > capacity_) {
      Reserve(new_length);
    }

    usize offset{length_};

    for (usize i{0}; i < length; ++i) {
      GetTStr()[offset++] = c;
    }

    length_ = new_length;
    GetTStr()[length_] = COMET_TCHAR('\0');
    return *this;
  }

  TString& Append(const TString& str);
  TString& Append(
      const TString& str, usize offset, usize length = kInvalidIndex);

  template <typename TChar>
  TString& Append(const TChar* str, usize length) {
    const auto new_length{length_ + length};

    if (new_length > capacity_) {
      Reserve(new_length);
    }

    Copy(GetTStr(), str, length, length_);
    length_ = new_length;
    GetTStr()[length_] = COMET_TCHAR('\0');
    return *this;
  }

  template <typename TChar>
  TString& Append(const TChar* str) {
    return Append(str, comet::GetLength(str));
  }

  template <typename TChar>
  TString& Append(std::initializer_list<TChar> cs) {
    return Append(cs.begin(), cs.size());
  }

  [[nodiscard]] TString GenerateSubString(
      usize offset = 0, usize count = kInvalidIndex) const;
  [[nodiscard]] bool IsContained(tchar c) const;
  [[nodiscard]] bool IsContained(const tchar* str) const;
  [[nodiscard]] bool IsContained(const tchar* str, usize len) const;
  [[nodiscard]] bool IsContained(const TString& str) const;

  [[nodiscard]] bool IsContainedInsensitive(tchar c) const;
  [[nodiscard]] bool IsContainedInsensitive(const tchar* str) const;
  [[nodiscard]] bool IsContainedInsensitive(const tchar* str, usize len) const;
  [[nodiscard]] bool IsContainedInsensitive(const TString& str) const;

  [[nodiscard]] usize GetIndex(tchar c) const;
  [[nodiscard]] usize GetLastIndexOf(
      tchar c, usize offset = kInvalidIndex) const noexcept;
  [[nodiscard]] usize GetNthToLastIndexOf(
      tchar c, usize count = 0, usize offset = kInvalidIndex) const noexcept;

  friend void Swap(TString& str1, TString& str2);

  [[nodiscard]] tchar& operator[](usize index);
  [[nodiscard]] const tchar& operator[](usize index) const;

  [[nodiscard]] const tchar* GetCTStr() const noexcept;
  [[nodiscard]] tchar* GetTStr() noexcept;

  [[nodiscard]] usize GetLength() const noexcept;
  [[nodiscard]] usize GetLengthWithNullTerminator() const noexcept;
  [[nodiscard]] unicode::TextMetrics MeasureText() const noexcept;
  [[nodiscard]] usize GetUtf8ByteCount() const noexcept;
  [[nodiscard]] usize GetCapacity() const noexcept;

  [[nodiscard]] bool IsEmpty() const noexcept;

  [[nodiscard]] const tchar& GetFirst() const noexcept;
  [[nodiscard]] const tchar& GetLast() const noexcept;

  operator const tchar*() const noexcept;

#ifdef COMET_DEBUG
  void AllowAlloc() noexcept;
  void DisallowAlloc() noexcept;
#endif  // COMET_DEBUG

 private:
  void ReserveStorage(usize capacity);
  void Deallocate();

  usize length_{0};
#ifdef COMET_DEBUG
  bool is_alloc_allowed_{true};
#endif  // COMET_DEBUG
  usize capacity_{kSSOCapacityThreshold};
  tchar* str_{nullptr};
  // Retain the selected allocator across storage changes. Do not own it.
  memory::Allocator* allocator_{nullptr};
  tchar sso_[kSSOCapacityThreshold + 1]{COMET_TCHAR('\0')};
};

#ifndef COMET_DEBUG
#define COMET_ALLOW_STR_ALLOC(str)
#define COMET_DISALLOW_STR_ALLOC(str)
#else
#define COMET_ALLOW_STR_ALLOC(str) str.AllowAlloc()
#define COMET_DISALLOW_STR_ALLOC(str) str.DisallowAlloc()
#endif  // !COMET_DEBUG

class CTStringView {
 public:
  CTStringView() noexcept : CTStringView{COMET_TCHAR(""), 0} {};

  CTStringView(const TString& str) noexcept
      : CTStringView{str.GetCTStr(), str.GetLength()} {}

  constexpr CTStringView(const tchar* str) noexcept
      : str_{str}, length_{comet::GetLength(str)} {}

  constexpr CTStringView(const tchar* str, usize length) noexcept
      : str_{str}, length_{length} {}

  constexpr CTStringView(const CTStringView& other) noexcept = default;
  constexpr CTStringView(CTStringView&& other) noexcept = default;

  constexpr CTStringView& operator=(const CTStringView& other) = default;
  constexpr CTStringView& operator=(CTStringView&& other) noexcept = default;

  ~CTStringView() = default;

  [[nodiscard]] constexpr const tchar& operator[](usize index) const {
    return str_[index];
  }

  [[nodiscard]] TString GenerateSubString(
      usize offset = 0, usize count = kInvalidIndex) const;

  [[nodiscard]] bool IsContained(tchar c) const {
    return comet::IsContained(str_, length_, c);
  }

  [[nodiscard]] bool IsContained(const tchar* str) const {
    if (str == nullptr) {
      return false;
    }

    return IsContained(str, comet::GetLength(str));
  }

  [[nodiscard]] bool IsContained(const tchar* str, usize len) const {
    if (str == nullptr || len == 0 || len > length_) {
      return false;
    }

    // TODO(m4jr0): Implement version that supports length as a parameter.
    return comet::IsContained(str_, str);
  }

  [[nodiscard]] bool IsContained(const TString& str) const {
    return IsContained(str.GetCTStr(), str.GetLength());
  }

  [[nodiscard]] bool IsContainedInsensitive(tchar c) const {
    return comet::IsContainedInsensitive(str_, internal::CharToStrInPlace(c));
  }

  [[nodiscard]] bool IsContainedInsensitive(const tchar* str) const {
    if (str == nullptr) {
      return false;
    }

    return IsContainedInsensitive(str, comet::GetLength(str));
  }

  [[nodiscard]] bool IsContainedInsensitive(const tchar* str, usize len) const {
    if (str == nullptr || len == 0 || len > length_) {
      return false;
    }

    // TODO(m4jr0): Implement version that supports length as a parameter.
    return comet::IsContainedInsensitive(str_, str);
  }

  [[nodiscard]] bool IsContainedInsensitive(const TString& str) const {
    return IsContainedInsensitive(str.GetCTStr(), str.GetLength());
  }

  [[nodiscard]] usize GetIndex(tchar c) const {
    return comet::GetIndex(str_, length_, c);
  }

  [[nodiscard]] usize GetLastIndexOf(tchar c, usize offset) const noexcept {
    return comet::GetLastIndexOf(GetCTStr(), length_, c, offset);
  }

  [[nodiscard]] usize GetNthToLastIndexOf(
      tchar c, usize count, usize offset) const noexcept {
    return comet::GetNthToLastIndexOf(GetCTStr(), length_, c, count, offset);
  }

  [[nodiscard]] constexpr usize GetLength() const noexcept { return length_; }

  [[nodiscard]] constexpr usize GetLengthWithNullTerminator() const noexcept {
    return length_ + 1;
  }

  [[nodiscard]] constexpr bool IsEmpty() const noexcept { return length_ == 0; }

  [[nodiscard]] constexpr const tchar* GetCTStr() const noexcept {
    return str_;
  }

  [[nodiscard]] const tchar& GetFirst() const noexcept { return str_[0]; }

  [[nodiscard]] const tchar& GetLast() const noexcept {
    return str_[length_ - 1];
  }

  constexpr operator const tchar*() const noexcept { return GetCTStr(); }

 private:
  const tchar* str_{nullptr};
  usize length_{0};
};

std::ostream& operator<<(std::ostream& stream, const TString& str);
std::ostream& operator<<(std::ostream& stream, const CTStringView& str);
[[nodiscard]] bool operator==(const TString& str1, const TString& str2);
[[nodiscard]] bool operator==(const TString& str1, const CTStringView& str2);
[[nodiscard]] bool operator==(const CTStringView& str1, const TString& str2);
[[nodiscard]] bool operator==(
    const CTStringView& str1, const CTStringView& str2);
[[nodiscard]] bool operator==(const TString& str1, const tchar* str2);
[[nodiscard]] bool operator==(const tchar* str1, const TString& str2);
[[nodiscard]] bool operator==(const CTStringView& str1, const tchar* str2);
[[nodiscard]] bool operator==(const tchar* str1, const CTStringView& str2);
[[nodiscard]] bool operator==(const TString& str, tchar c);
[[nodiscard]] bool operator==(tchar c, const TString& str);
[[nodiscard]] bool operator==(const CTStringView& str, tchar c);
[[nodiscard]] bool operator==(tchar c, const CTStringView& str);
[[nodiscard]] bool operator!=(const TString& str1, const TString& str2);
[[nodiscard]] bool operator!=(const TString& str1, const CTStringView& str2);
[[nodiscard]] bool operator!=(const CTStringView& str1, const TString& str2);
[[nodiscard]] bool operator!=(
    const CTStringView& str1, const CTStringView& str2);
[[nodiscard]] bool operator!=(const TString& str1, const tchar* str2);
[[nodiscard]] bool operator!=(const tchar* str1, const TString& str2);
[[nodiscard]] bool operator!=(const CTStringView& str1, const tchar* str2);
[[nodiscard]] bool operator!=(const tchar* str1, const CTStringView& str2);
[[nodiscard]] bool operator!=(const TString& str, tchar c);
[[nodiscard]] bool operator!=(tchar c, const TString& str);
[[nodiscard]] bool operator!=(const CTStringView& str, tchar c);
[[nodiscard]] bool operator!=(tchar c, const CTStringView& str);
[[nodiscard]] bool operator<(const TString& str1, const TString& str2);
[[nodiscard]] bool operator<(const TString& str1, const CTStringView& str2);
[[nodiscard]] bool operator<(const CTStringView& str1, const TString& str2);
[[nodiscard]] bool operator<(
    const CTStringView& str1, const CTStringView& str2);
[[nodiscard]] bool operator<(const TString& str1, const tchar* str2);
[[nodiscard]] bool operator<(const tchar* str1, const TString& str2);
[[nodiscard]] bool operator<(const CTStringView& str1, const tchar* str2);
[[nodiscard]] bool operator<(const tchar* str1, const CTStringView& str2);
[[nodiscard]] bool operator<(const TString& str, tchar c);
[[nodiscard]] bool operator<(tchar c, const TString& str);
[[nodiscard]] bool operator<(const CTStringView& str, tchar c);
[[nodiscard]] bool operator<(tchar c, const CTStringView& str);
[[nodiscard]] bool operator<=(const TString& str1, const TString& str2);
[[nodiscard]] bool operator<=(const TString& str1, const CTStringView& str2);
[[nodiscard]] bool operator<=(const CTStringView& str1, const TString& str2);
[[nodiscard]] bool operator<=(
    const CTStringView& str1, const CTStringView& str2);
[[nodiscard]] bool operator<=(const TString& str1, const tchar* str2);
[[nodiscard]] bool operator<=(const tchar* str1, const TString& str2);
[[nodiscard]] bool operator<=(const CTStringView& str1, const tchar* str2);
[[nodiscard]] bool operator<=(const tchar* str1, const CTStringView& str2);
[[nodiscard]] bool operator<=(const TString& str, tchar c);
[[nodiscard]] bool operator<=(tchar c, const TString& str);
[[nodiscard]] bool operator<=(const CTStringView& str, tchar c);
[[nodiscard]] bool operator<=(tchar c, const CTStringView& str);
[[nodiscard]] bool operator>(const TString& str1, const TString& str2);
[[nodiscard]] bool operator>(const TString& str1, const CTStringView& str2);
[[nodiscard]] bool operator>(const CTStringView& str1, const TString& str2);
[[nodiscard]] bool operator>(
    const CTStringView& str1, const CTStringView& str2);
[[nodiscard]] bool operator>(const TString& str1, const tchar* str2);
[[nodiscard]] bool operator>(const tchar* str1, const TString& str2);
[[nodiscard]] bool operator>(const CTStringView& str1, const tchar* str2);
[[nodiscard]] bool operator>(const tchar* str1, const CTStringView& str2);
[[nodiscard]] bool operator>(const TString& str, tchar c);
[[nodiscard]] bool operator>(tchar c, const TString& str);
[[nodiscard]] bool operator>(const CTStringView& str, tchar c);
[[nodiscard]] bool operator>(tchar c, const CTStringView& str);
[[nodiscard]] bool operator>=(const TString& str1, const TString& str2);
[[nodiscard]] bool operator>=(const TString& str1, const CTStringView& str2);
[[nodiscard]] bool operator>=(const CTStringView& str1, const TString& str2);
[[nodiscard]] bool operator>=(
    const CTStringView& str1, const CTStringView& str2);
[[nodiscard]] bool operator>=(const TString& str1, const tchar* str2);
[[nodiscard]] bool operator>=(const tchar* str1, const TString& str2);
[[nodiscard]] bool operator>=(const CTStringView& str1, const tchar* str2);
[[nodiscard]] bool operator>=(const tchar* str1, const CTStringView& str2);
[[nodiscard]] bool operator>=(const TString& str, tchar c);
[[nodiscard]] bool operator>=(tchar c, const TString& str);
[[nodiscard]] bool operator>=(const CTStringView& str, tchar c);
[[nodiscard]] bool operator>=(tchar c, const CTStringView& str);
[[nodiscard]] TString operator+(const TString& str1, const TString& str2);
[[nodiscard]] TString operator+(const TString& str1, const CTStringView& str2);
[[nodiscard]] TString operator+(const CTStringView& str1, const TString& str2);
[[nodiscard]] TString operator+(
    const CTStringView& str1, const CTStringView& str2);
[[nodiscard]] TString operator+(const TString& str1, const tchar* str2);
[[nodiscard]] TString operator+(const tchar* str1, const TString& str2);
[[nodiscard]] TString operator+(const CTStringView& str1, const tchar* str2);
[[nodiscard]] TString operator+(const tchar* str1, const CTStringView& str2);
[[nodiscard]] TString operator+(const TString& str, tchar c);
[[nodiscard]] TString operator+(tchar c, const TString& str);
TString& operator+=(TString& str1, const TString& str2);
TString& operator+=(TString& str1, const CTStringView& str2);
TString& operator+=(TString& str1, const tchar* str2);
TString& operator+=(TString& str, tchar c);
[[nodiscard]] TString operator/(const TString& str1, const TString& str2);
[[nodiscard]] TString operator/(const TString& str1, const CTStringView& str2);
[[nodiscard]] TString operator/(const CTStringView& str1, const TString& str2);
[[nodiscard]] TString operator/(
    const CTStringView& str1, const CTStringView& str2);
[[nodiscard]] TString operator/(const TString& str1, const tchar* str2);
[[nodiscard]] TString operator/(const tchar* str1, const TString& str2);
[[nodiscard]] TString operator/(const CTStringView& str1, const tchar* str2);
[[nodiscard]] TString operator/(const tchar* str1, const CTStringView& str2);
[[nodiscard]] TString operator/(const TString& str, tchar c);
[[nodiscard]] TString operator/(tchar c, const TString& str);
TString& operator/=(TString& str1, const TString& str2);
TString& operator/=(TString& str1, const CTStringView& str2);
TString& operator/=(TString& str1, const tchar* str2);
TString& operator/=(TString& str, tchar c);

[[nodiscard]] HashValue GenerateHash(const TString& value);
[[nodiscard]] HashValue GenerateHash(const CTStringView& value);

#define COMET_CTSTRING_VIEW(str) (CTStringView{COMET_TCHAR(str)})
}  // namespace comet

#endif  // COMET_CORE_STRING_TSTRING_H_
