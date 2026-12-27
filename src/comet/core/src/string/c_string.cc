// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_core_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/core/string/c_string.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <string>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/memory_utils.h"

namespace comet {
s32 Compare(const schar* str1, const schar* str2) {
  return std::strcmp(str1, str2);
}

s32 Compare(const wchar* str1, const wchar* str2) {
  return std::wcscmp(str1, str2);
}

s32 Compare(const schar* str1, const schar* str2, usize length) {
  return std::strncmp(str1, str2, length);
}

s32 Compare(const wchar* str1, const wchar* str2, usize length) {
  return std::wcsncmp(str1, str2, length);
}

namespace {
template <typename Char>
s32 CompareRanges(const Char* lhs, usize lhs_length, const Char* rhs,
                  usize rhs_length) {
  const auto common{math::Min(lhs_length, rhs_length)};
  if (common) {
    s32 order{0};
    if constexpr (is_same_v<Char, schar>) {
      order = memory::CompareMemory(lhs, rhs, common);
    } else {
      order = std::wmemcmp(lhs, rhs, common);
    }
    if (order != 0) return order;
  }

  if (lhs_length == rhs_length) return 0;
  return lhs_length < rhs_length ? -1 : 1;
}
}  // namespace

s32 Compare(const schar* lhs, usize lhs_length, const schar* rhs,
            usize rhs_length) {
  return CompareRanges(lhs, lhs_length, rhs, rhs_length);
}

s32 Compare(const wchar* lhs, usize lhs_length, const wchar* rhs,
            usize rhs_length) {
  return CompareRanges(lhs, lhs_length, rhs, rhs_length);
}

bool AreStringsEqual(const schar* str1, const schar* str2) {
  if (str1 == nullptr && str2 == nullptr) {
    return true;
  }

  if (str1 == nullptr || str2 == nullptr) {
    return false;
  }

  return Compare(str1, str2) == 0;
}

bool AreStringsEqual(const wchar* str1, const wchar* str2) {
  if (str1 == nullptr && str2 == nullptr) {
    return true;
  }

  if (str1 == nullptr || str2 == nullptr) {
    return false;
  }

  return Compare(str1, str2) == 0;
}

bool AreStringsEqual(const schar* str1, usize str1_len, const schar* str2,
                     usize str2_len) {
  if (str1_len != str2_len) {
    return false;
  }

  if (str1_len == 0) {
    return true;
  }

  if (str1 == nullptr || str2 == nullptr) {
    return false;
  }

  return Compare(str1, str1_len, str2, str2_len) == 0;
}

bool AreStringsEqual(const wchar* str1, usize str1_len, const wchar* str2,
                     usize str2_len) {
  if (str1_len != str2_len) {
    return false;
  }

  if (str1_len == 0) {
    return true;
  }

  if (str1 == nullptr || str2 == nullptr) {
    return false;
  }

  return Compare(str1, str1_len, str2, str2_len) == 0;
}

s32 CompareInsensitive(const schar* str1, const schar* str2) {
#ifdef COMET_GCC
  return strcasecmp(str1, str2);
#elif defined(COMET_MSVC)
  return _stricmp(str1, str2);
#endif  // COMET_GCC
}

s32 CompareInsensitive(const wchar* str1, const wchar* str2) {
#ifdef COMET_GCC
  return wcscasecmp(str1, str2);
#elif defined(COMET_MSVC)
  return _wcsicmp(str1, str2);
#endif  // COMET_GCC
}

s32 CompareInsensitive(const schar* str1, const schar* str2, usize length) {
#ifdef COMET_GCC
  return strncasecmp(str1, str2, length);
#elif defined(COMET_MSVC)
  return _strnicmp(str1, str2, length);
#endif  // COMET_GCC
}

s32 CompareInsensitive(const wchar* str1, const wchar* str2, usize length) {
#ifdef COMET_GCC
  return wcsncasecmp(str1, str2, length);
#elif defined(COMET_MSVC)
  return _wcsnicmp(str1, str2, length);
#endif  // COMET_GCC
}

bool AreStringsEqualInsensitive(const schar* str1, const schar* str2) {
  if (str1 == nullptr && str2 == nullptr) {
    return true;
  }

  if (str1 == nullptr || str2 == nullptr) {
    return false;
  }

  return CompareInsensitive(str1, str2) == 0;
}

bool AreStringsEqualInsensitive(const wchar* str1, const wchar* str2) {
  if (str1 == nullptr && str2 == nullptr) {
    return true;
  }

  if (str1 == nullptr || str2 == nullptr) {
    return false;
  }

  return CompareInsensitive(str1, str2) == 0;
}

bool AreStringsEqualInsensitive(const schar* str1, usize str1_len,
                                const schar* str2, usize str2_len) {
  if (str1_len != str2_len) {
    return false;
  }

  if (str1 == nullptr && str2 == nullptr) {
    return true;
  }

  if (str1 == nullptr || str2 == nullptr) {
    return false;
  }

  return CompareInsensitive(str1, str2, str1_len) == 0;
}

bool AreStringsEqualInsensitive(const wchar* str1, usize str1_len,
                                const wchar* str2, usize str2_len) {
  if (str1_len != str2_len) {
    return false;
  }

  if (str1 == nullptr && str2 == nullptr) {
    return true;
  }

  if (str1 == nullptr || str2 == nullptr) {
    return false;
  }

  return CompareInsensitive(str1, str2, str1_len) == 0;
}

bool IsContained(const schar* str, const schar* to_find) {
  if (str == nullptr || to_find == nullptr) {
    return false;
  }

  return std::strstr(str, to_find) != nullptr;
}

bool IsContained(const wchar* str, const wchar* to_find) {
  if (str == nullptr || to_find == nullptr) {
    return false;
  }

  return std::wcsstr(str, to_find) != nullptr;
}

bool IsContainedInsensitive(const schar* str, const schar* to_find) {
  if (str == nullptr || to_find == nullptr) {
    return false;
  }

  const auto to_find_len{GetLength(to_find)};

  if (to_find_len == 0) {
    return true;
  }

  for (const auto* p{str}; *p != '\0'; ++p) {
    if (CompareInsensitive(p, to_find, to_find_len) == 0) {
      return true;
    }
  }

  return false;
}

bool IsContainedInsensitive(const wchar* str, const wchar* to_find) {
  if (str == nullptr || to_find == nullptr) {
    return false;
  }

  const auto to_find_len{GetLength(to_find)};

  if (to_find_len == 0) {
    return true;
  }

  for (const auto* p{str}; *p != '\0'; ++p) {
    if (CompareInsensitive(p, to_find, to_find_len) == 0) {
      return true;
    }
  }

  return false;
}

bool IsSpace(schar c) { return std::isspace(c); }

bool IsSpace(wchar c) { return std::iswspace(c); }

bool IsAlpha(schar c) { return std::isalpha(c); }

bool IsAlpha(wchar c) { return std::iswalpha(c); }

bool IsEmpty(const schar* str, usize str_len) {
  COMET_ASSERT(str != nullptr, "c_string::IsEmpty", "string is null");
  return str_len == 0 || str[0] == '\0';
}

bool IsEmpty(const wchar* str, usize str_len) {
  COMET_ASSERT(str != nullptr, "c_string::IsEmpty", "string is null");
  return str_len == 0 || str[0] == L'\0';
}

schar* Copy(schar* dst, const schar* src, usize length, usize dst_offset,
            usize src_offset) {
  COMET_ASSERT(src != nullptr, "c_string::Copy", "source string is null");
  COMET_ASSERT(dst != nullptr, "c_string::Copy", "destination string is null");

#ifdef COMET_MSVC
  [[maybe_unused]] auto result{
      strncpy_s(dst + dst_offset, length + 1, src + src_offset, length)};

  COMET_ASSERT(result == 0, "c_string::Copy", "string copy failed");
#else
  return std::strncpy(dst + dst_offset, src + src_offset, length);
#endif  // COMET_MSVC
  return dst;
}

wchar* Copy(wchar* dst, const schar* src, usize length, usize dst_offset,
            usize src_offset) {
  COMET_ASSERT(src != nullptr, "c_string::Copy", "source string is null");
  COMET_ASSERT(dst != nullptr, "c_string::Copy", "destination string is null");

#ifdef COMET_MSVC
  [[maybe_unused]] usize out_count;
  [[maybe_unused]] auto result{mbstowcs_s(
      &out_count, dst + dst_offset, length + 1, src + src_offset, length)};

  COMET_ASSERT(result == 0, "c_string::Copy", "string copy failed");
#else
  std::mbstowcs(dst + dst_offset, src + src_offset, length);
#endif  // COMET_MSVC
  return dst;
}

schar* Copy(schar* dst, const wchar* src, usize length, usize dst_offset,
            usize src_offset) {
  COMET_ASSERT(src != nullptr, "c_string::Copy", "source string is null");
  COMET_ASSERT(dst != nullptr, "c_string::Copy", "destination string is null");

#ifdef COMET_MSVC
  [[maybe_unused]] usize out_count;
  [[maybe_unused]] auto result{wcstombs_s(
      &out_count, dst + dst_offset, length + 1, src + src_offset, length)};

  COMET_ASSERT(result == 0, "c_string::Copy", "string copy failed");
#else
  std::wcstombs(dst + dst_offset, src + src_offset, length);
#endif  // COMET_MSVC
  return dst;
}

wchar* Copy(wchar* dst, const wchar* src, usize length, usize dst_offset,
            usize src_offset) {
  COMET_ASSERT(src != nullptr, "c_string::Copy", "source string is null");
  COMET_ASSERT(dst != nullptr, "c_string::Copy", "destination string is null");

#ifdef COMET_MSVC
  [[maybe_unused]] auto result{
      wcsncpy_s(dst + dst_offset, length + 1, src + src_offset, length)};

  COMET_ASSERT(result == 0, "c_string::Copy", "string copy failed");
#else
  std::wcsncpy(dst + dst_offset, src + src_offset, length);
#endif  // COMET_MSVC
  return dst;
}

schar* TrimLeft(schar* str, usize length, usize* new_length) {
  return internal::TrimLeft(str, length, new_length);
}

wchar* TrimLeft(wchar* str, usize length, usize* new_length) {
  return internal::TrimLeft(str, length, new_length);
}

schar* TrimRight(schar* str, usize length, usize* new_length) {
  return internal::TrimRight(str, length, new_length);
}

wchar* TrimRight(wchar* str, usize length, usize* new_length) {
  return internal::TrimRight(str, length, new_length);
}

schar* Trim(schar* str, usize length, usize* new_length) {
  return internal::Trim(str, length, new_length);
}

wchar* Trim(wchar* str, usize length, usize* new_length) {
  return internal::Trim(str, length, new_length);
}

void GetSubString(schar* dst, const schar* src, usize src_length, usize offset,
                  usize length) {
  return internal::GetSubString(dst, src, src_length, offset, length);
}

void GetSubString(wchar* dst, const wchar* src, usize src_length, usize offset,
                  usize length) {
  return internal::GetSubString(dst, src, src_length, offset, length);
}

void FillWith(schar* str, usize str_length, schar c, usize offset,
              usize length) {
  internal::FillWith(str, str_length, c, offset, length);
}

void FillWith(wchar* str, usize str_length, wchar c, usize offset,
              usize length) {
  internal::FillWith(str, str_length, c, offset, length);
}

schar ToUpper(schar c) { return static_cast<schar>(std::toupper(c)); }

wchar ToUpper(wchar c) { return static_cast<wchar>(std::towupper(c)); }

schar ToLower(schar c) { return static_cast<schar>(std::tolower(c)); }

wchar ToLower(wchar c) { return static_cast<wchar>(std::towlower(c)); }

void Clear(schar* str, usize str_len) { FillWith(str, str_len, '\0'); }

void Clear(wchar* str, usize str_len) { FillWith(str, str_len, L'\0'); }

usize GetIndexOf(const schar* str, char c, usize length, usize offset) {
  return internal::GetIndexOf(str, c, length, offset);
}

usize GetIndexOf(const wchar* str, char c, usize length, usize offset) {
  return internal::GetIndexOf(str, c, length, offset);
}

usize GetLastIndexOf(const schar* str, usize length, schar c, usize offset) {
  return internal::GetLastIndexOf(str, length, c, offset);
}

usize GetLastIndexOf(const wchar* str, usize length, wchar c, usize offset) {
  return internal::GetLastIndexOf(str, length, c, offset);
}

usize GetNthToLastIndexOf(const schar* str, usize str_length, schar to_search,
                          usize count, usize offset) {
  return internal::GetNthToLastIndexOf(str, str_length, to_search, count,
                                       offset);
}

usize GetNthToLastIndexOf(const wchar* str, usize str_length, wchar to_search,
                          usize count, usize offset) {
  return internal::GetNthToLastIndexOf(str, str_length, to_search, count,
                                       offset);
}

usize GetFirstNonWhiteSpaceIndex(const schar* str, usize str_len) {
  return internal::GetFirstNonWhiteSpaceIndex(str, str_len);
}

usize GetFirstNonWhiteSpaceIndex(const wchar* str, usize str_len) {
  return internal::GetFirstNonWhiteSpaceIndex(str, str_len);
}

usize GetFirstDifferentCharacterIndex(const schar* str, usize str_len,
                                      schar c) {
  return internal::GetFirstDifferentCharacterIndex(str, str_len, c);
}

usize GetFirstDifferentCharacterIndex(const wchar* str, usize str_len,
                                      wchar c) {
  return internal::GetFirstDifferentCharacterIndex(str, str_len, c);
}

usize GetLastNonWhiteSpaceIndex(const schar* str, usize str_len) {
  return internal::GetLastNonWhiteSpaceIndex(str, str_len);
}

usize GetLastNonWhiteSpaceIndex(const wchar* str, usize str_len) {
  return internal::GetLastNonWhiteSpaceIndex(str, str_len);
}

usize GetLastNonCharacterIndex(const schar* str, usize str_len, schar c) {
  return internal::GetLastNonCharacterIndex(str, str_len, c);
}

usize GetLastNonCharacterIndex(const wchar* str, usize str_len, wchar c) {
  return internal::GetLastNonCharacterIndex(str, str_len, c);
}

u8 ParseU8(const schar* str) { return static_cast<u8>(std::stoul(str)); }

u8 ParseU8(const wchar* str) {
  wchar* p{nullptr};
  return static_cast<u8>(std::wcstoul(str, &p, 10));
}

u16 ParseU16(const schar* str) { return static_cast<u16>(std::stoul(str)); }

u16 ParseU16(const wchar* str) {
  wchar* p{nullptr};
  return static_cast<u16>(std::wcstoul(str, &p, 10));
}

u32 ParseU32(const schar* str) { return static_cast<u32>(std::stoul(str)); }

u32 ParseU32(const wchar* str) {
  wchar* p{nullptr};
  return static_cast<u32>(std::wcstoul(str, &p, 10));
}

u64 ParseU64(const schar* str) { return static_cast<u64>(std::stoull(str)); }

u64 ParseU64(const wchar* str) {
  wchar* p{nullptr};
  return static_cast<u64>(std::wcstoull(str, &p, 10));
}

s8 ParseS8(const schar* str) { return static_cast<s8>(std::stoi(str)); }

s8 ParseS8(const wchar* str) {
#ifdef COMET_MSVC
  return static_cast<s8>(_wtoi(str));
#else
  wchar* p{nullptr};
  return static_cast<s8>(std::wcstol(str, &p, 10));
#endif  // COMET_MSVC
}

s16 ParseS16(const schar* str) { return static_cast<s16>(std::stoi(str)); }

s16 ParseS16(const wchar* str) {
#ifdef COMET_MSVC
  return static_cast<s16>(_wtoi(str));
#else
  wchar* p{nullptr};
  return static_cast<s16>(std::wcstol(str, &p, 10));
#endif  // COMET_MSVC
}

s32 ParseS32(const schar* str) { return static_cast<s32>(std::stoi(str)); }

s32 ParseS32(const wchar* str) {
#ifdef COMET_MSVC
  return static_cast<s32>(_wtoi(str));
#else
  wchar* p{nullptr};
  return static_cast<s32>(std::wcstol(str, &p, 10));
#endif  // COMET_MSVC
}

s64 ParseS64(const schar* str) { return static_cast<s64>(std::stoll(str)); }

s64 ParseS64(const wchar* str) {
  wchar* p{nullptr};
  return static_cast<s64>(std::wcstoll(str, &p, 10));
}

f32 ParseF32(const schar* str) { return static_cast<f32>(std::stod(str)); }

f32 ParseF32(const wchar* str) {
  wchar* p{nullptr};
  return static_cast<f32>(std::wcstod(str, &p));
}

f64 ParseF64(const schar* str) { return static_cast<f32>(std::stold(str)); }

f64 ParseF64(const wchar* str) {
  wchar* p{nullptr};
  return static_cast<f32>(std::wcstold(str, &p));
}

usize ParseIndex(const schar* str) {
  return static_cast<usize>(std::stoull(str));
}

usize ParseIndex(const wchar* str) {
  wchar* p{nullptr};
  return static_cast<usize>(std::wcstoull(str, &p, 10));
}

ux ParseUx(const schar* str) {
#ifdef COMET_64
  return static_cast<ux>(std::stoull(str));
#else
  return static_cast<ux>(std::stoul(str));
#endif  // COMET_64
}

ux ParseUx(const wchar* str) {
  wchar* p{nullptr};
#ifdef COMET_64
  return static_cast<ux>(std::wcstoull(str, &p, 10));
#else
  return static_cast<ux>(std::wcstoul(str, &p, 10));
#endif  // COMET_64
}

sx ParseSx(const schar* str) {
#ifdef COMET_64
  return static_cast<sx>(std::stol(str));
#else
  return static_cast<sx>(std::stoi(str));
#endif  // COMET_64
}

sx ParseSx(const wchar* str) {
#ifdef COMET_64
  wchar* p{nullptr};
  return static_cast<sx>(std::wcstol(str, &p, 10));
#else
#ifdef COMET_MSVC
  return static_cast<sx>(_wtoi(str));
#else
  wchar* p{nullptr};
  return static_cast<sx>(std::wcstol(str, &p, 10));
#endif  // COMET_MSVC
#endif  // COMET_64
}

fx ParseFx(const schar* str) {
#ifdef COMET_64
  return static_cast<fx>(std::stold(str));
#else
  return static_cast<fx>(std::stod(str));
#endif  // COMET_64
}

fx ParseFx(const wchar* str) {
  wchar* p{nullptr};
#ifdef COMET_64
  return static_cast<fx>(std::wcstold(str, &p));
#else
  return static_cast<fx>(std::wcstod(str, &p));
#endif  // COMET_64
}

bool ParseBool(const schar* str) { return internal::ParseBool(str); }

bool ParseBool(const wchar* str) { return internal::ParseBool(str); }

void ConvertToStr(u8 number, schar* buffer, usize buffer_len, usize* out_len) {
  // TODO(m4jr0): Optimize function.
  std::snprintf(buffer, buffer_len, "%" PRIu8, number);

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(u8 number, wchar* buffer, usize buffer_len, usize* out_len) {
  // TODO(m4jr0): Optimize function.
  std::swprintf(buffer, buffer_len, L"%" PRIu8, number);

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(u16 number, schar* buffer, usize buffer_len, usize* out_len) {
  // TODO(m4jr0): Optimize function.
  std::snprintf(buffer, buffer_len, "%" PRIu16, number);

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(u16 number, wchar* buffer, usize buffer_len, usize* out_len) {
  // TODO(m4jr0): Optimize function.
  std::swprintf(buffer, buffer_len, L"%" PRIu16, number);

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(u32 number, schar* buffer, usize buffer_len, usize* out_len) {
  // TODO(m4jr0): Optimize function.
  std::snprintf(buffer, buffer_len, "%" PRIu32, number);

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(u32 number, wchar* buffer, usize buffer_len, usize* out_len) {
  // TODO(m4jr0): Optimize function.
  std::swprintf(buffer, buffer_len, L"%" PRIu32, number);

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(u64 number, schar* buffer, usize buffer_len, usize* out_len) {
  // TODO(m4jr0): Optimize function.
  std::snprintf(buffer, buffer_len, "%" PRIu64, number);

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(u64 number, wchar* buffer, usize buffer_len, usize* out_len) {
  // TODO(m4jr0): Optimize function.
  std::swprintf(buffer, buffer_len, L"%" PRIu64, number);

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(s8 number, schar* buffer, usize buffer_len, usize* out_len) {
  // TODO(m4jr0): Optimize function.
  std::snprintf(buffer, buffer_len, "%" PRId8, number);

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(s8 number, wchar* buffer, usize buffer_len, usize* out_len) {
  // TODO(m4jr0): Optimize function.
  std::swprintf(buffer, buffer_len, L"%" PRId8, number);

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(s16 number, schar* buffer, usize buffer_len, usize* out_len) {
  // TODO(m4jr0): Optimize function.
  std::snprintf(buffer, buffer_len, "%" PRId16, number);

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(s16 number, wchar* buffer, usize buffer_len, usize* out_len) {
  // TODO(m4jr0): Optimize function.
  std::swprintf(buffer, buffer_len, L"%" PRId16, number);

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(s32 number, schar* buffer, usize buffer_len, usize* out_len) {
  // TODO(m4jr0): Optimize function.
  std::snprintf(buffer, buffer_len, "%" PRId32, number);

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(s32 number, wchar* buffer, usize buffer_len, usize* out_len) {
  // TODO(m4jr0): Optimize function.
  std::swprintf(buffer, buffer_len, L"%" PRId32, number);

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(s64 number, schar* buffer, usize buffer_len, usize* out_len) {
  // TODO(m4jr0): Optimize function.
  std::snprintf(buffer, buffer_len, "%" PRId64, number);

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(s64 number, wchar* buffer, usize buffer_len, usize* out_len) {
  // TODO(m4jr0): Optimize function.
  std::swprintf(buffer, buffer_len, L"%" PRId64, number);

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(bool boolean, schar* buffer, usize buffer_len,
                  usize* out_len) {
  std::snprintf(buffer, buffer_len, "%s", boolean ? "true" : "false");

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

void ConvertToStr(bool boolean, wchar* buffer, usize buffer_len,
                  usize* out_len) {
  std::swprintf(buffer, buffer_len, L"%ls",
                boolean == true ? L"true" : L"false");

  if (out_len != nullptr) {
    *out_len = GetLength(buffer);
  }
}

s32 VFormatToBuffer(schar* buffer, usize buffer_size, const schar* format,
                    va_list args) {
  if (buffer == nullptr || buffer_size == 0 || format == nullptr) {
    return -1;
  }

  buffer[0] = '\0';
  const auto result{std::vsnprintf(buffer, buffer_size, format, args)};

  if (result < 0) {
    buffer[0] = '\0';
  }

  return result;
}

s32 FormatToBuffer(schar* buffer, usize buffer_size, const schar* format, ...) {
  va_list args;
  va_start(args, format);
  const auto result{VFormatToBuffer(buffer, buffer_size, format, args)};
  va_end(args);

  return result;
}
}  // namespace comet
