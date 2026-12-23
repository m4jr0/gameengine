// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_COMPRESSION_COMPRESSION_H_
#define COMET_CORE_COMPRESSION_COMPRESSION_H_

#include "comet/core/container/array.h"
#include "comet/core/essentials.h"

namespace comet {
// LZ4 takes signed int byte counts. Compression also has a smaller input limit.
inline constexpr usize kLz4MaxIntSize{static_cast<usize>(kS32Max)};

[[nodiscard]] bool AreValidLz4BlockSizes(usize packed_size,
                                         usize unpacked_size);
[[nodiscard]] bool TryCompressLz4(const Array<u8>& src, Array<u8>& dst);
[[nodiscard]] bool TryCompressLz4(const u8* src, usize src_size,
                                  Array<u8>& dst);

// The raw destination must have room for size bytes. Discard its contents
// on failure. Array overloads publish only complete results.
[[nodiscard]] bool TryDecompressLz4(const u8* src, usize src_size, usize size,
                                     u8* dst);
[[nodiscard]] bool TryDecompressLz4(const Array<u8>& src, usize size,
                                    Array<u8>& dst);
[[nodiscard]] bool TryDecompressLz4(const u8* src, usize src_size, usize size,
                                    Array<u8>& dst);

u32 CompressF32Rl(f32 f, u32 bit_count);

f32 DecompressF32Rl(u32 quantized, u32 bit_count);

u32 CompressF32Rl(f32 f, f32 min, f32 max, u32 bit_count);

f32 DecompressF32Rl(u32 quantized, f32 min, f32 max, u32 bit_count);
}  // namespace comet

#endif  // COMET_CORE_COMPRESSION_COMPRESSION_H_
