// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_CONCATENATE_H_
#define PRISM_CONCATENATE_H_

// External. ///////////////////////////////////////////////////////////////////
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

namespace prism {
namespace detail {
inline std::string ConcatenateParts(
    std::initializer_list<std::string_view> parts) {
  std::string result{};
  std::size_t size{0};

  for (const auto part : parts) {
    if (part.size() > result.max_size() - size) {
      throw std::length_error("concatenated string exceeds maximum size");
    }

    size += part.size();
  }

  result.reserve(size);
  for (const auto part : parts) result.append(part);
  return result;
}
}  // namespace detail

// Borrow each fragment for the duration of the call and return owned text.
// Convert once so the sizing and copying passes share the same lengths.
template <typename... Parts>
  requires(std::convertible_to<const Parts&, std::string_view> && ...)
[[nodiscard]] inline std::string Concatenate(const Parts&... parts) {
  return detail::ConcatenateParts({std::string_view{parts}...});
}
}  // namespace prism

#endif  // PRISM_CONCATENATE_H_
