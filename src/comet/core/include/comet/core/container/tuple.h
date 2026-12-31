// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_CONTAINER_TUPLE_H_
#define COMET_CORE_CONTAINER_TUPLE_H_

// External. ///////////////////////////////////////////////////////////////////
#include <functional>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/primitive.h"
#include "comet/core/type_trait.h"

namespace comet {
namespace internal {
// The index keeps repeated types distinct, even in a tuple of identical values.
template <usize Index, typename T>
struct TupleElement {
  T value;
};

template <typename Indices, typename... Types>
struct TupleStorage;

template <usize... Indices, typename... Types>
struct TupleStorage<std::index_sequence<Indices...>, Types...>
    : TupleElement<Indices, Types>... {
  constexpr TupleStorage() = default;

  template <typename... Args>
  explicit constexpr TupleStorage(Args&&... args)
      : TupleElement<Indices, Types>(std::forward<Args>(args))... {}
};

template <usize Index, typename T>
[[nodiscard]] constexpr T& GetTupleElement(
    TupleElement<Index, T>& element) noexcept {
  return element.value;
}

template <usize Index, typename T>
[[nodiscard]] constexpr const T& GetTupleElement(
    const TupleElement<Index, T>& element) noexcept {
  return element.value;
}

template <usize Index, typename T>
[[nodiscard]] constexpr T&& GetTupleElement(
    TupleElement<Index, T>&& element) noexcept {
  return std::forward<T>(element.value);
}

template <usize Index, typename T>
[[nodiscard]] constexpr const T&& GetTupleElement(
    const TupleElement<Index, T>&& element) noexcept {
  return static_cast<const T&&>(element.value);
}
}  // namespace internal

template <typename... Types>
class Tuple {
 private:
  using Indices = std::index_sequence_for<Types...>;

 public:
  constexpr Tuple()
    requires(is_default_constructible_v<Types> && ...)
  = default;

  template <typename... Args>
    requires(
        sizeof...(Args) == sizeof...(Types) &&
        (is_constructible_v<Types, Args &&> && ...))
  explicit constexpr Tuple(Args&&... args)
      : storage_{std::forward<Args>(args)...} {}

  [[nodiscard]] static constexpr usize GetSize() noexcept {
    return sizeof...(Types);
  }

  template <usize Index>
  [[nodiscard]] constexpr decltype(auto) Get() & noexcept {
    return internal::GetTupleElement<Index>(storage_);
  }

  template <usize Index>
  [[nodiscard]] constexpr decltype(auto) Get() const& noexcept {
    return internal::GetTupleElement<Index>(storage_);
  }

  template <usize Index>
  [[nodiscard]] constexpr decltype(auto) Get() && noexcept {
    return internal::GetTupleElement<Index>(std::move(storage_));
  }

  template <usize Index>
  [[nodiscard]] constexpr decltype(auto) Get() const&& noexcept {
    return internal::GetTupleElement<Index>(std::move(storage_));
  }

  template <typename Fn>
  constexpr decltype(auto) Apply(Fn&& fn) & {
    return Invoke(*this, std::forward<Fn>(fn), Indices{});
  }

  template <typename Fn>
  constexpr decltype(auto) Apply(Fn&& fn) const& {
    return Invoke(*this, std::forward<Fn>(fn), Indices{});
  }

  template <typename Fn>
  constexpr decltype(auto) Apply(Fn&& fn) && {
    return Invoke(std::move(*this), std::forward<Fn>(fn), Indices{});
  }

  template <typename Fn>
  constexpr decltype(auto) Apply(Fn&& fn) const&& {
    return Invoke(std::move(*this), std::forward<Fn>(fn), Indices{});
  }

 private:
  template <typename Self, typename Fn, usize... I>
  static constexpr decltype(auto) Invoke(
      Self&& self, Fn&& fn, std::index_sequence<I...>) {
    return std::invoke(
        std::forward<Fn>(fn), std::forward<Self>(self).template Get<I>()...);
  }

  internal::TupleStorage<Indices, Types...> storage_{};
};

template <typename... Args>
Tuple(Args&&...) -> Tuple<decay_t<Args>...>;
}  // namespace comet

#endif  // COMET_CORE_CONTAINER_TUPLE_H_
