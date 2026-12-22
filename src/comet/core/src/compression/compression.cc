// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_core_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/core/compression/compression.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include "lz4.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/math/math_scalar.h"

namespace comet {
bool AreValidLz4BlockSizes(usize packed_size, usize unpacked_size) {
  // A match length extension encodes up to 255 additional bytes per byte.
  constexpr usize kMaxExpansionRatio{256};
  return packed_size > 0 &&
         unpacked_size > 0 &&
         packed_size <= static_cast<usize>(kS32Max) &&
         unpacked_size <= static_cast<usize>(kS32Max) &&
         math::DivideRoundUp(unpacked_size, kMaxExpansionRatio) <= packed_size;
}

bool TryCompressLz4(const Array<u8>& src, Array<u8>& dst) {
  return TryCompressLz4(src.GetData(), src.GetSize(), dst);
}

bool TryCompressLz4(const u8* src, usize src_size, Array<u8>& dst) {
  if (!src || !src_size || src_size > LZ4_MAX_INPUT_SIZE) return false;
  const auto size{static_cast<s32>(src_size)};
  const auto bound{LZ4_compressBound(size)};
  if (bound <= 0) return false;

  Array<u8> buffer{dst.GetAllocator()};
  buffer.Resize(bound);
  const auto written{LZ4_compress_default(
      reinterpret_cast<const schar*>(src),
      reinterpret_cast<schar*>(buffer.GetData()), size, bound)};
  if (written <= 0) return false;
  buffer.Resize(written);
  dst = std::move(buffer);
  return true;
}

bool TryDecompressLz4(const u8* src, usize src_size, usize size, u8* dst) {
  if (!src || !dst || !AreValidLz4BlockSizes(src_size, size)) return false;
  return LZ4_decompress_safe(reinterpret_cast<const schar*>(src),
                             reinterpret_cast<schar*>(dst),
                             static_cast<s32>(src_size),
                             static_cast<s32>(size)) == static_cast<s32>(size);
}

bool TryDecompressLz4(const Array<u8>& src, usize size, Array<u8>& dst) {
  return TryDecompressLz4(src.GetData(), src.GetSize(), size, dst);
}

bool TryDecompressLz4(const u8* src, usize src_size, usize size,
                      Array<u8>& dst) {
  if (!src || !AreValidLz4BlockSizes(src_size, size)) return false;
  Array<u8> buffer{dst.GetAllocator()};
  buffer.Resize(size);
  if (!TryDecompressLz4(src, src_size, size, buffer.GetData())) return false;
  dst = std::move(buffer);
  return true;
}

u32 CompressF32Rl(f32 f, u32 bit_count) {
  const auto interval_count{static_cast<u32>(1 << bit_count)};
  const auto scaled{f * static_cast<f32>(interval_count - 1)};
  auto rounded{static_cast<u32>(scaled + .5f)};

  if (rounded > interval_count - 1) {
    rounded = interval_count - 1;
  }

  return rounded;
}

f32 DecompressF32Rl(u32 quantized, u32 bit_count) {
  const auto interval_count{1 << bit_count};
  const auto interval_size{1.0f / static_cast<f32>(interval_count - 1)};
  return static_cast<f32>(quantized) * interval_size;
}

u32 CompressF32Rl(f32 f, f32 min, f32 max, u32 bit_count) {
  COMET_ASSERT(min <= f && f <= max, "CompressF32Rl",
               "float value is out of bounds", "value", f, "min", min, "max",
               max);
  f = (f - min) / (max - min);
  const auto quantized{CompressF32Rl(f, bit_count)};
  return quantized;
}

f32 DecompressF32Rl(u32 quantized, f32 min, f32 max, u32 bit_count) {
  const auto f{DecompressF32Rl(quantized, bit_count)};
  return min + (f * (max - min));
}
}  // namespace comet
