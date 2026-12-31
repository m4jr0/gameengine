// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_CONTAINER_ITERATOR_H_
#define COMET_CORE_CONTAINER_ITERATOR_H_

// External. ///////////////////////////////////////////////////////////////////
#include <iterator>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/core/type_trait.h"

namespace comet {
template <typename T, bool IsConst>
class ContiguousIteratorImpl {
 public:
  using iterator_category = std::random_access_iterator_tag;
  using difference_type = std::ptrdiff_t;
  using value_type = T;
  using pointer = conditional_t<IsConst, const T*, T*>;
  using reference = conditional_t<IsConst, const T&, T&>;

  constexpr ContiguousIteratorImpl() noexcept = default;

  constexpr ContiguousIteratorImpl(pointer ptr) noexcept : ptr_{ptr} {}

  [[nodiscard]] constexpr reference operator*() const noexcept { return *ptr_; }

  [[nodiscard]] constexpr pointer operator->() const noexcept { return ptr_; }

  [[nodiscard]] constexpr bool operator==(
      const ContiguousIteratorImpl& other) const noexcept {
    return ptr_ == other.ptr_;
  }

  [[nodiscard]] constexpr bool operator!=(
      const ContiguousIteratorImpl& other) const noexcept {
    return ptr_ != other.ptr_;
  }

  constexpr ContiguousIteratorImpl& operator++() noexcept {
    ++ptr_;
    return *this;
  }

  constexpr ContiguousIteratorImpl operator++(int) noexcept {
    const auto tmp{*this};
    ++(*this);
    return tmp;
  }

  constexpr ContiguousIteratorImpl& operator--() noexcept {
    --ptr_;
    return *this;
  }

  constexpr ContiguousIteratorImpl operator--(int) noexcept {
    const auto tmp{*this};
    --(*this);
    return tmp;
  }

  constexpr ContiguousIteratorImpl& operator+=(
      difference_type offset) noexcept {
    ptr_ += offset;
    return *this;
  }

  constexpr ContiguousIteratorImpl& operator-=(
      difference_type offset) noexcept {
    ptr_ -= offset;
    return *this;
  }

  [[nodiscard]] constexpr ContiguousIteratorImpl operator+(
      difference_type offset) const noexcept {
    return ContiguousIteratorImpl{ptr_ + offset};
  }

  [[nodiscard]] constexpr ContiguousIteratorImpl operator-(
      difference_type offset) const noexcept {
    return ContiguousIteratorImpl{ptr_ - offset};
  }

  [[nodiscard]] constexpr difference_type operator-(
      const ContiguousIteratorImpl& other) const noexcept {
    return ptr_ - other.ptr_;
  }

  [[nodiscard]] constexpr bool operator<(
      const ContiguousIteratorImpl& other) const noexcept {
    return ptr_ < other.ptr_;
  }

  [[nodiscard]] constexpr bool operator<=(
      const ContiguousIteratorImpl& other) const noexcept {
    return ptr_ <= other.ptr_;
  }

  [[nodiscard]] constexpr bool operator>(
      const ContiguousIteratorImpl& other) const noexcept {
    return ptr_ > other.ptr_;
  }

  [[nodiscard]] constexpr bool operator>=(
      const ContiguousIteratorImpl& other) const noexcept {
    return ptr_ >= other.ptr_;
  }

  [[nodiscard]] constexpr reference operator[](
      difference_type index) const noexcept {
    return *(ptr_ + index);
  }

 private:
  pointer ptr_{nullptr};
};

template <typename T>
using ContiguousIterator = ContiguousIteratorImpl<T, false>;

template <typename T>
using ConstContiguousIterator = ContiguousIteratorImpl<T, true>;
}  // namespace comet

#define COMET_POPULATE_ITERATOR(DataType, DataPtr, SizeValue)                 \
  using Iterator = comet::ContiguousIterator<DataType>;                       \
  using ConstIterator = comet::ConstContiguousIterator<DataType>;             \
                                                                              \
  [[nodiscard]] constexpr Iterator begin() noexcept {                         \
    return Iterator{DataPtr};                                                 \
  }                                                                           \
                                                                              \
  [[nodiscard]] constexpr Iterator end() noexcept {                           \
    return Iterator{DataPtr + SizeValue};                                     \
  }                                                                           \
                                                                              \
  [[nodiscard]] constexpr ConstIterator begin() const noexcept {              \
    return ConstIterator{DataPtr};                                            \
  }                                                                           \
                                                                              \
  [[nodiscard]] constexpr ConstIterator end() const noexcept {                \
    return ConstIterator{DataPtr + SizeValue};                                \
  }                                                                           \
                                                                              \
  [[nodiscard]] constexpr ConstIterator cbegin() const noexcept {             \
    return ConstIterator{DataPtr};                                            \
  }                                                                           \
                                                                              \
  [[nodiscard]] constexpr ConstIterator cend() const noexcept {               \
    return ConstIterator{DataPtr + SizeValue};                                \
  }                                                                           \
                                                                              \
  [[nodiscard]] constexpr std::reverse_iterator<Iterator> rbegin() noexcept { \
    return std::reverse_iterator<Iterator>(end());                            \
  }                                                                           \
                                                                              \
  [[nodiscard]] constexpr std::reverse_iterator<Iterator> rend() noexcept {   \
    return std::reverse_iterator<Iterator>(begin());                          \
  }                                                                           \
                                                                              \
  [[nodiscard]] constexpr std::reverse_iterator<ConstIterator> rbegin()       \
      const noexcept {                                                        \
    return std::reverse_iterator<ConstIterator>(end());                       \
  }                                                                           \
                                                                              \
  [[nodiscard]] constexpr std::reverse_iterator<ConstIterator> rend()         \
      const noexcept {                                                        \
    return std::reverse_iterator<ConstIterator>(begin());                     \
  }                                                                           \
                                                                              \
  [[nodiscard]] constexpr std::reverse_iterator<ConstIterator> crbegin()      \
      const noexcept {                                                        \
    return std::reverse_iterator<ConstIterator>(end());                       \
  }                                                                           \
                                                                              \
  [[nodiscard]] constexpr std::reverse_iterator<ConstIterator> crend()        \
      const noexcept {                                                        \
    return std::reverse_iterator<ConstIterator>(begin());                     \
  }

#endif  // COMET_CORE_CONTAINER_ITERATOR_H_
