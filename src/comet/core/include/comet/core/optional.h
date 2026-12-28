// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_OPTIONAL_H_
#define COMET_CORE_OPTIONAL_H_

// External. ///////////////////////////////////////////////////////////////////
#include <memory>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/core/type_trait.h"

namespace comet {
// Owns a value inline. Use a nullable pointer for a borrowed object.
template <typename T>
class [[nodiscard]] Optional {
  static_assert(is_object_v<T> && !is_array_v<T> && is_destructible_v<T>);

  // Trivial payloads can copy the union and flag together. Otherwise the
  // destination may need to start or end the lifetime of its own value.
  static constexpr bool kTrivial{is_trivially_copyable_v<T>};
  static constexpr bool kCopyAssignable{
      is_copy_constructible_v<T> && is_copy_assignable_v<T>};
  static constexpr bool kMoveAssignable{
      is_move_constructible_v<T> && is_move_assignable_v<T>};

 public:
  constexpr Optional() noexcept : empty_{0} {}

  explicit constexpr Optional(const T& value) noexcept(
      is_nothrow_copy_constructible_v<T>)
    requires(is_copy_constructible_v<T>)
      : value_(value), has_value_{true} {}

  explicit constexpr Optional(T&& value) noexcept(
      is_nothrow_move_constructible_v<T>)
    requires(is_move_constructible_v<T>)
      : value_(std::move(value)), has_value_{true} {}

  constexpr Optional(const Optional&)
    requires(kTrivial)
  = default;
  constexpr Optional(Optional&&)
    requires(kTrivial)
  = default;

  constexpr Optional(const Optional& other) noexcept(
      is_nothrow_copy_constructible_v<T>)
    requires(!kTrivial && is_copy_constructible_v<T>)
      : Optional{} {
    if (other.has_value_) Emplace(other.value_);
  }

  constexpr Optional(Optional&& other) noexcept(
      is_nothrow_move_constructible_v<T>)
    requires(!kTrivial && is_move_constructible_v<T>)
      : Optional{} {
    if (other.has_value_) Emplace(std::move(other.value_));
  }

  constexpr Optional& operator=(const Optional&)
    requires(kTrivial && kCopyAssignable)
  = default;
  constexpr Optional& operator=(Optional&&)
    requires(kTrivial && kMoveAssignable)
  = default;

  constexpr Optional& operator=(const Optional& other) noexcept(
      is_nothrow_copy_constructible_v<T> && is_nothrow_copy_assignable_v<T>)
    requires(!kTrivial && kCopyAssignable)
  {
    return AssignFrom(other);
  }

  constexpr Optional& operator=(Optional&& other) noexcept(
      is_nothrow_move_constructible_v<T> && is_nothrow_move_assignable_v<T>)
    requires(!kTrivial && kMoveAssignable)
  {
    return AssignFrom(std::move(other));
  }

  constexpr ~Optional()
    requires(is_trivially_destructible_v<T>)
  = default;
  constexpr ~Optional() { Reset(); }

  [[nodiscard]] constexpr bool HasValue() const noexcept { return has_value_; }

  explicit constexpr operator bool() const noexcept { return HasValue(); }

  [[nodiscard]] constexpr T* TryGet() & noexcept {
    return has_value_ ? std::addressof(value_) : nullptr;
  }

  [[nodiscard]] constexpr const T* TryGet() const& noexcept {
    return has_value_ ? std::addressof(value_) : nullptr;
  }

  const T* TryGet() const&& = delete;

  // GetValue requires a present value. Moving it out leaves the slot occupied.
  [[nodiscard]] constexpr T& GetValue() & noexcept {
    COMET_ASSERT(HasValue(), "Optional::GetValue", "optional is empty");
    return value_;
  }

  [[nodiscard]] constexpr const T& GetValue() const& noexcept {
    COMET_ASSERT(HasValue(), "Optional::GetValue", "optional is empty");
    return value_;
  }

  [[nodiscard]] constexpr T&& GetValue() && noexcept {
    return std::move(GetValue());
  }

  template <typename U>
  [[nodiscard]] constexpr T GetValueOr(U&& fallback) const& {
    if (has_value_) return value_;
    return static_cast<T>(std::forward<U>(fallback));
  }

  template <typename U>
  [[nodiscard]] constexpr T GetValueOr(U&& fallback) && {
    if (has_value_) return std::move(value_);
    return static_cast<T>(std::forward<U>(fallback));
  }

  template <typename... Args>
  constexpr T& Emplace(Args&&... args) {
    Reset();
    // Publish the value only after construction succeeds.
    std::construct_at(std::addressof(value_), std::forward<Args>(args)...);
    has_value_ = true;
    return value_;
  }

  constexpr void Reset() noexcept {
    if (!has_value_) return;
    has_value_ = false;
    std::destroy_at(std::addressof(value_));
    empty_ = 0;
  }

 private:
  template <typename Other>
  constexpr Optional& AssignFrom(Other&& other) {
    if (this == std::addressof(other)) return *this;

    if (!other.has_value_) {
      Reset();
    } else if (has_value_) {
      value_ = std::forward<Other>(other).value_;
    } else {
      Emplace(std::forward<Other>(other).value_);
    }

    return *this;
  }

  // The union provides T's size and alignment without default-constructing T.
  union {
    u8 empty_;
    T value_;
  };
  bool has_value_{false};
};
}  // namespace comet

#endif  // COMET_CORE_OPTIONAL_H_
