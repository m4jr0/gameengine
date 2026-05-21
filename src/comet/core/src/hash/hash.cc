// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_core_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/core/hash/hash.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/hash/crc32.h"

namespace comet {
HashValue32 HashCrC32(const void* data, usize length) {
  return internal::HashCrc32Bytes(static_cast<const u8*>(data), length);
}

void HashSha256(std::ifstream& stream, schar* buffer, usize buffer_len) {
  COMET_ASSERT(buffer_len >= kSha256DigestSize, "hash::HashSha256",
               "buffer is too small", "buffer_len", buffer_len, "required_len",
               kSha256DigestSize);
  picosha2::hash256(stream, buffer, buffer + buffer_len);
}

HashValue32 GenerateHash32(bool value) {
  return static_cast<HashValue32>(value) * kFnvPrime32;
}

HashValue32 GenerateHash32(s8 value) {
  return GenerateHash32(static_cast<u32>(static_cast<u8>(value)));
}

HashValue32 GenerateHash32(u8 value) {
  return GenerateHash32(static_cast<HashValue32>(value));
}

HashValue32 GenerateHash32(s16 value) {
  return GenerateHash32(static_cast<u32>(static_cast<u16>(value)));
}

HashValue32 GenerateHash32(u16 value) {
  return GenerateHash32(static_cast<HashValue32>(value));
}

HashValue32 GenerateHash32(s32 value) {
  return GenerateHash32(static_cast<u32>(value));
}

HashValue32 GenerateHash32(u32 value) { return value * kFnvPrime32; }

HashValue32 GenerateHash32(s64 value) {
  return static_cast<HashValue32>(value) ^
         static_cast<HashValue32>(value >> 32);
}

HashValue32 GenerateHash32(u64 value) {
  return static_cast<HashValue32>(value) ^
         static_cast<HashValue32>(value >> 32);
}

HashValue32 GenerateHash32(f32 value) {
  union Tmp {
    f32 f;
    u32 u;
  };

  Tmp bits{value};
  return bits.u * kFnvPrime32;
}

HashValue32 GenerateHash32(f64 value) {
  union Tmp {
    f64 f;
    u64 u;
  };

  Tmp bits{value};
  return NarrowHash(bits.u * kFnvPrime64);
}

HashValue32 GenerateHash32(schar value) {
  return GenerateHash32(static_cast<u8>(value));
}

HashValue32 GenerateHash32(wchar value) {
  return GenerateHash32(static_cast<HashValue32>(value));
}

HashValue32 GenerateHash32(const schar* value) {
  if (value == nullptr) {
    return 0;
  }

  HashValue32 hash{kFnvOffsetBasis32};

  while (*value != '\0') {
    hash ^= static_cast<HashValue32>(static_cast<u8>(*value));
    hash *= kFnvPrime32;
    ++value;
  }

  return hash;
}

HashValue32 GenerateHash32(const wchar* value) {
  if (value == nullptr) {
    return 0;
  }

  HashValue32 hash{kFnvOffsetBasis32};

  while (*value != L'\0') {
    hash ^= static_cast<HashValue32>(*value);
    hash *= kFnvPrime32;
    ++value;
  }

  return hash;
}

HashValue32 GenerateHash32(const void* value) {
  if (value == nullptr) {
    return 0;
  }

  const auto cast{reinterpret_cast<uptr>(value)};
  return static_cast<HashValue32>(cast) ^ static_cast<HashValue32>(cast >> 32);
}

HashValue64 GenerateHash64(bool value) {
  return static_cast<HashValue64>(value) * kFnvPrime64;
}

HashValue64 GenerateHash64(s8 value) {
  return GenerateHash64(static_cast<HashValue64>(static_cast<u8>(value)));
}

HashValue64 GenerateHash64(u8 value) {
  return GenerateHash64(static_cast<HashValue64>(value));
}

HashValue64 GenerateHash64(s16 value) {
  return GenerateHash64(static_cast<HashValue64>(static_cast<u16>(value)));
}

HashValue64 GenerateHash64(u16 value) {
  return GenerateHash64(static_cast<HashValue64>(value));
}

HashValue64 GenerateHash64(s32 value) {
  return GenerateHash64(static_cast<u32>(value));
}

HashValue64 GenerateHash64(u32 value) {
  return static_cast<HashValue64>(value) * kFnvPrime64;
}

HashValue64 GenerateHash64(s64 value) {
  return GenerateHash64(static_cast<HashValue64>(value));
}

HashValue64 GenerateHash64(u64 value) { return value * kFnvPrime64; }

HashValue64 GenerateHash64(f32 value) {
  union Tmp {
    f32 f;
    u32 u;
  };

  Tmp bits{value};
  return GenerateHash64(bits.u);
}

HashValue64 GenerateHash64(f64 value) {
  union Tmp {
    f64 f;
    u64 u;
  };

  Tmp bits{value};
  return GenerateHash64(bits.u);
}

HashValue64 GenerateHash64(schar value) {
  return GenerateHash64(static_cast<HashValue64>(static_cast<u8>(value)));
}

HashValue64 GenerateHash64(wchar value) {
  return GenerateHash64(static_cast<HashValue64>(value));
}

HashValue64 GenerateHash64(const schar* value) {
  if (value == nullptr) {
    return 0;
  }

  HashValue64 hash{kFnvOffsetBasis64};

  while (*value != '\0') {
    hash ^= static_cast<HashValue64>(static_cast<u8>(*value));
    hash *= kFnvPrime64;
    ++value;
  }

  return hash;
}

HashValue GenerateHash(const schar* value, usize length) {
  if (value == nullptr) {
    return 0;
  }

  HashValue hash{kFnvOffsetBasis64};

  for (usize i{0}; i < length; ++i) {
    hash ^= static_cast<HashValue>(static_cast<u8>(value[i]));
    hash *= kFnvPrime64;
  }

  return hash;
}

HashValue64 GenerateHash64(const wchar* value) {
  if (value == nullptr) {
    return 0;
  }

  HashValue64 hash{kFnvOffsetBasis64};

  while (*value != L'\0') {
    hash ^= static_cast<HashValue64>(*value);
    hash *= kFnvPrime64;
    ++value;
  }

  return hash;
}

HashValue GenerateHash(const wchar* value, usize length) {
  if (value == nullptr) {
    return 0;
  }

  HashValue64 hash{kFnvOffsetBasis64};

  for (usize i{0}; i < length; ++i) {
    hash ^= static_cast<HashValue64>(value[i]);
    hash *= kFnvPrime64;
  }

  return hash;
}

HashValue64 GenerateHash64(const void* value) {
  if (value == nullptr) {
    return 0;
  }

  return GenerateHash64(static_cast<u64>(reinterpret_cast<uptr>(value)));
}

HashValue GenerateHash(bool value) { return GenerateHash64(value); }

HashValue GenerateHash(s8 value) { return GenerateHash64(value); }

HashValue GenerateHash(u8 value) { return GenerateHash64(value); }

HashValue GenerateHash(s16 value) { return GenerateHash64(value); }

HashValue GenerateHash(u16 value) { return GenerateHash64(value); }

HashValue GenerateHash(s32 value) { return GenerateHash64(value); }

HashValue GenerateHash(u32 value) { return GenerateHash64(value); }

HashValue GenerateHash(s64 value) { return GenerateHash64(value); }

HashValue GenerateHash(u64 value) { return GenerateHash64(value); }

HashValue GenerateHash(f32 value) { return GenerateHash64(value); }

HashValue GenerateHash(f64 value) { return GenerateHash64(value); }

HashValue GenerateHash(schar value) { return GenerateHash64(value); }

HashValue GenerateHash(wchar value) { return GenerateHash64(value); }

HashValue GenerateHash(const schar* value) { return GenerateHash64(value); }

HashValue GenerateHash(const wchar* value) { return GenerateHash64(value); }

HashValue GenerateHash(const void* value) { return GenerateHash64(value); }
}  // namespace comet
