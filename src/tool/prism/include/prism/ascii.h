// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_ASCII_H_
#define PRISM_ASCII_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

namespace prism {
namespace ascii {
[[nodiscard]] constexpr bool IsDigit(char c) noexcept {
  return c >= '0' && c <= '9';
}

[[nodiscard]] constexpr bool IsHexDigit(char c) noexcept {
  return IsDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

[[nodiscard]] constexpr bool IsLower(char c) noexcept {
  return c >= 'a' && c <= 'z';
}

[[nodiscard]] constexpr bool IsUpper(char c) noexcept {
  return c >= 'A' && c <= 'Z';
}

[[nodiscard]] constexpr bool IsLetter(char c) noexcept {
  return IsLower(c) || IsUpper(c);
}

[[nodiscard]] constexpr char ToUpper(char c) noexcept {
  return IsLower(c) ? static_cast<char>(c - 'a' + 'A') : c;
}

[[nodiscard]] constexpr bool IsIdentifierStart(char c) noexcept {
  return IsLetter(c) || c == '_';
}

[[nodiscard]] constexpr bool IsIdentifierContinue(char c) noexcept {
  return IsIdentifierStart(c) || IsDigit(c);
}

[[nodiscard]] constexpr bool IsIdentifier(std::string_view text) noexcept {
  if (text.empty() || !IsIdentifierStart(text.front())) return false;

  for (const char c : text.substr(1)) {
    if (!IsIdentifierContinue(c)) return false;
  }

  return true;
}

// ASCII reserves values 0x00 through 0x1F and 0x7F for control characters,
// including null, tab, line feed, escape and delete.
inline constexpr unsigned char kSpace{0x20};
inline constexpr unsigned char kDelete{0x7f};

[[nodiscard]] constexpr bool IsAscii(unsigned char c) noexcept {
  return c <= kDelete;
}

[[nodiscard]] constexpr bool IsControl(unsigned char c) noexcept {
  return c < kSpace || c == kDelete;
}

// Bytes above DEL are outside ASCII.
[[nodiscard]] constexpr bool IsPrintable(unsigned char c) noexcept {
  return c >= kSpace && c < kDelete;
}
}  // namespace ascii
}  // namespace prism

#endif  // PRISM_ASCII_H_
