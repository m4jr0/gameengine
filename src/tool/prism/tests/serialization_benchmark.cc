// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include <chrono>
#include <cstdio>
#include <cstring>

#include "comet/core/memory/allocator/default_allocator.h"
#include "comet/core/serialization/array_serialization.h"

int main() {
  using namespace comet;
  using namespace comet::serialization;
  constexpr usize kCount{1024 * 1024};
  constexpr usize kRepeats{20};
  auto* allocator{&memory::GetDefaultAllocator()};
  auto input{Array<u32>::WithCapacity(allocator, kCount)};
  input.Resize(kCount);
  for (usize i{0}; i < kCount; ++i) input[i] = static_cast<u32>(i);
  usize size{};
  if (!GetSerializedSize(input, size)) return 1;
  auto bytes{Array<u8>::WithCapacity(allocator, size)};
  bytes.Resize(size);
  auto reference{Array<u8>::WithCapacity(allocator, size)};
  reference.Resize(size);
  auto scalar_write = [&]() {
    BinaryWriter writer{reference.GetData(), size};
    if (!Serialize(writer, static_cast<u64>(kCount))) return false;
    for (const auto element : input) {
      if (!Serialize(writer, element)) return false;
    }
    return true;
  };
  auto bulk_write = [&]() {
    BinaryWriter writer{bytes.GetData(), size};
    return Serialize(writer, input);
  };
  auto scalar_size = [&]() {
    SizeArchive archive{};
    if (!Serialize(archive, static_cast<u64>(kCount))) return false;
    for (const auto element : input) {
      if (!Serialize(archive, element)) return false;
    }
    return archive.GetOffset() == size;
  };
  auto bulk_size = [&]() {
    usize result{};
    return GetSerializedSize(input, result) && result == size;
  };
  auto scalar_read = [&]() {
    BinaryReader reader{reference.GetData(), size};
    u64 count{};
    if (!Deserialize(reader, count) || count != kCount) return false;
    auto output{Array<u32>::WithCapacity(allocator, kCount)};
    for (usize i{0}; i < kCount; ++i) {
      auto& element{output.EmplaceLast()};
      if (!Deserialize(reader, element)) return false;
    }
    return std::memcmp(output.GetData(), input.GetData(),
                       kCount * sizeof(u32)) == 0;
  };
  auto bulk_read = [&]() {
    BinaryReader reader{bytes.GetData(), size, allocator, kCount * sizeof(u32),
                        kCount};
    Array<u32> output{};
    return Deserialize(reader, output) && output.GetSize() == kCount &&
           std::memcmp(output.GetData(), input.GetData(),
                       kCount * sizeof(u32)) == 0;
  };
  if (!scalar_write() || !bulk_write() ||
      std::memcmp(bytes.GetData(), reference.GetData(), size) != 0)
    return 1;
  auto measure = [&](const char* name, auto&& operation) {
    if (!operation()) return false;
    const auto start{std::chrono::steady_clock::now()};
    for (usize i{0}; i < kRepeats; ++i) {
      if (!operation()) return false;
    }
    const auto elapsed{std::chrono::duration<double, std::milli>(
                           std::chrono::steady_clock::now() - start)
                           .count()};
    std::printf("%s: %.3f ms/op\n", name, elapsed / kRepeats);
    return true;
  };
  std::printf("u32 array: %zu elements, %zu bytes, %zu repetitions\n",
              static_cast<size_t>(kCount), static_cast<size_t>(size),
              static_cast<size_t>(kRepeats));
  return measure("scalar size", scalar_size) &&
                 measure("bulk size", bulk_size) &&
                 measure("scalar write", scalar_write) &&
                 measure("bulk write", bulk_write) &&
                 measure("scalar read", scalar_read) &&
                 measure("bulk read", bulk_read)
             ? 0
             : 1;
}
