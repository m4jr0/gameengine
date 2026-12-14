// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string_view>
#include <vector>

#include "fixture.h"
#include "comet/core/memory/allocator/default_allocator.h"
#include "comet/core/serialization/array_serialization.h"
#include "comet/core/serialization/math_serialization.h"
#include "comet/core/serialization/string_serialization.h"

namespace {
using namespace comet;
using namespace comet::serialization;
using serialization_experiment::Fixture;
using serialization_experiment::Vertex;

Fixture MakeFixture(usize count, usize texture_size) {
  auto* allocator{&memory::GetDefaultAllocator()};
  Fixture value{};
  value.enabled = true;
  value.id = -42;
  const u8 name[]{5, 0, 0, 0, 0, 0, 0, 0, 0x41, 0xc3, 0xa9, 0xce, 0xbb};
  BinaryReader reader{name, sizeof(name), allocator, 128, 32};
  if (!Deserialize(reader, value.name)) std::abort();
  value.vertices = Array<Vertex>::WithCapacity(allocator, count);
  for (usize i{0}; i < count; ++i) {
    auto& vertex{value.vertices.EmplaceLast()};
    vertex.position = math::Vec3{static_cast<f32>(i), 2.f, -3.f};
    vertex.normal = math::Vec3{0.f, 1.f, 0.f};
    vertex.weight = .5f;
  }
  value.samples = Array<Array<f32>>{allocator};
  for (usize i{0}; i < (count > 10 ? 256 : 2); ++i) {
    auto& sample{value.samples.EmplaceLast(allocator)};
    for (usize j{0}; j < (count > 10 ? 256 : 3); ++j) {
      sample.PushLast(static_cast<f32>(i + j));
    }
  }
  value.texture = Array<u8>::WithCapacity(allocator, texture_size);
  value.texture.Resize(texture_size);
  for (usize i{0}; i < texture_size; ++i) {
    value.texture[i] = static_cast<u8>(i % 251);
  }
  return value;
}

bool Encode(const Fixture& value, std::vector<u8>& bytes) {
  usize size{};
  if (!GetSerializedSize(value, size)) return false;
  bytes.resize(size);
  BinaryWriter writer{bytes.data(), bytes.size()};
  return Serialize(writer, value) && writer.GetOffset() == size;
}

bool Decode(const u8* data, usize size, Fixture& value) {
  BinaryReader reader{data, size, &memory::GetDefaultAllocator(),
                      128 * 1024 * 1024, 16 * 1024 * 1024};
  return DeserializeExact(reader, value);
}

bool Benchmark() {
  for (const auto count : {usize{2}, usize{100000}}) {
    auto value{MakeFixture(count, count == 2 ? 17 : 4 * 1024 * 1024)};
    std::vector<u8> bytes, check;
    if (!Encode(value, bytes)) return false;
    Fixture decoded{};
    if (!Decode(bytes.data(), bytes.size(), decoded) ||
        !Encode(decoded, check) || check != bytes) return false;
    auto measure = [&](const char* name, auto operation) {
      const auto start{std::chrono::steady_clock::now()};
      for (usize i{0}; i < 20; ++i) {
        if (!operation()) return false;
      }
      const auto ms{std::chrono::duration<double, std::milli>(
          std::chrono::steady_clock::now() - start).count() / 20};
      std::printf("%s: %.6f ms/op\n", name, ms);
      return true;
    };
    std::printf("mixed fixture: %zu vertices, %zu bytes\n",
                static_cast<size_t>(count), bytes.size());
    if (!measure("size", [&] {
          usize size{};
          return GetSerializedSize(value, size) && size == bytes.size();
        }) ||
        !measure("write", [&] {
          BinaryWriter writer{bytes.data(), bytes.size()};
          return Serialize(writer, value);
        }) ||
        !measure("read", [&] {
          Fixture output{};
          return Decode(bytes.data(), bytes.size(), output);
        })) return false;
  }
  return true;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc == 2 && std::string_view{argv[1]} == "benchmark") {
    return Benchmark() ? 0 : 1;
  }
  if (argc != 3) return 1;
  auto value{MakeFixture(2, 17)};
  std::vector<u8> expected;
  if (!Encode(value, expected)) return 1;
  const std::string_view mode{argv[1]};
  if (mode == "write") {
    std::ofstream file{argv[2], std::ios::binary};
    file.write(reinterpret_cast<const char*>(expected.data()), expected.size());
    return file ? 0 : 1;
  }
  if (mode != "read") return 1;
  std::ifstream file{argv[2], std::ios::binary};
  if (!file) return 1;
  std::vector<u8> bytes{std::istreambuf_iterator<char>{file},
                        std::istreambuf_iterator<char>{}};
  Fixture decoded{};
  std::vector<u8> actual;
  if (!Decode(bytes.data(), bytes.size(), decoded) ||
      !Encode(decoded, actual) || actual != expected) return 1;
  for (usize i{0}; i < bytes.size(); ++i) {
    if (Decode(bytes.data(), i, decoded)) return 1;
    if (!Encode(decoded, actual) || actual != expected) return 1;
  }
  auto reject = [&](std::vector<u8> invalid) {
    return !Decode(invalid.data(), invalid.size(), decoded) &&
           Encode(decoded, actual) && actual == expected;
  };
  auto invalid{bytes};
  invalid[0] = 2;
  if (!reject(invalid)) return 1;
  invalid = bytes;
  invalid[13] = 0xff;
  if (!reject(invalid)) return 1;
  invalid = bytes;
  for (usize i{5}; i < 13; ++i) invalid[i] = 0xff;
  if (!reject(invalid)) return 1;
  invalid = bytes;
  invalid.push_back(0);
  if (!reject(invalid)) return 1;
  BinaryReader limited{bytes.data(), bytes.size(),
                       &memory::GetDefaultAllocator(), 1, 1};
  if (DeserializeExact(limited, decoded)) return 1;
  std::puts("C++ reference and malformed input checks passed");
  return 0;
}
