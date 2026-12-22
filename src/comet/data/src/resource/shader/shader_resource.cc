// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/resource/shader/shader_resource.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/id/string_id.h"
#include "comet/core/memory/memory_utils.h"
#include "comet/core/string/c_string.h"
#include "comet/data/resource/resource_id_serialization.h"

namespace comet {
namespace resource {
const ShaderResource::TypeId ShaderResource::kResourceTypeId{
    COMET_STRING_ID(ShaderResource::kResourceTypeName.data())};

ShaderResource::Id ShaderResource::GetId() const noexcept { return Id{id}; }

namespace {
using namespace serialization;

template <typename A, typename... T>
bool Fields(A& archive, T&... values) {
  if constexpr (is_same_v<A, BinaryReader>)
    return (Deserialize(archive, values) && ...);
  else
    return (Serialize(archive, values) && ...);
}

template <typename A, usize N>
bool Text(A& archive, const schar (&text)[N], usize length) {
  return length < N &&
         Serialize(archive, length) &&
         archive.WriteBytes(text, length);
}

template <usize N>
bool Text(BinaryReader& reader, schar (&text)[N], usize& length) {
  if (!Deserialize(reader, length) ||
      length >= N ||
      !reader.ReadBytes(text, length))
    return false;
  text[length] = '\0';
  return true;
}

template <typename A, typename T, typename Visit>
bool List(A& archive, const Array<T>& values, Visit visit) {
  if (!Serialize(archive, values.GetSize())) return false;
  for (const auto& value : values)
    if (!visit(value)) return false;
  return true;
}

template <typename T, typename Visit>
bool List(BinaryReader& reader, Array<T>& values, Visit visit) {
  usize count{};
  // The smallest list element is a module resource ID.
  if (!Deserialize(reader, count) ||
      count > reader.GetRemainingSize() / sizeof(RawResourceId) ||
      !reader.ClaimCollection(count, sizeof(T)))
    return false;
  values = Array<T>::WithCapacity(reader.GetAllocator(), count);
  for (usize i{0}; i < count; ++i)
    if (!visit(values.EmplaceLast())) return false;
  return true;
}

// Keep one field order for sizing, writing and reading the compact descriptor.
// Text buffers store only their used prefix in the resource.
template <typename A, typename Descriptor>
bool VisitDescriptor(A& archive, Descriptor& descr) {
  const auto field = [&](auto& value) {
    return Text(archive, value.name, value.name_len) &&
           Fields(archive, value.type, value.array_count);
  };
  const auto binding = [&](auto& value) {
    return Text(archive, value.name, value.name_len) &&
           Fields(archive, value.type, value.scope, value.layout, value.set,
                  value.binding, value.descriptor_count, value.image_semantic,
                  value.stages) &&
           List(archive, value.fields, field);
  };
  const auto push_constant = [&](auto& value) {
    return Text(archive, value.name, value.name_len) &&
           Fields(archive, value.stages) &&
           List(archive, value.fields, field);
  };
  const auto define = [&](auto& value) {
    return Text(archive, value.name, value.name_len) &&
           Text(archive, value.value, value.value_len);
  };
  const auto module = [&](auto& id) { return Fields(archive, id); };
  return Fields(archive, descr.rasterizer.is_wireframe,
                descr.rasterizer.is_depth_bias, descr.rasterizer.cull_mode,
                descr.depth_stencil.is_depth_test,
                descr.depth_stencil.is_depth_write,
                descr.depth_stencil.compare_op, descr.topology,
                descr.vertex_layout) &&
         List(archive, descr.shader_module_resource_ids, module) &&
         List(archive, descr.defines, define) &&
         List(archive, descr.bindings, binding) &&
         List(archive, descr.push_constants, push_constant);
}
}  // namespace

usize GetSizeFromDescr(const ShaderResourceDescr& descr) {
  SizeArchive size{};
  return VisitDescriptor(size, descr) ? size.GetOffset() : 0;
}

const schar** GetActiveShaderEngineDefines(usize& count) {
  static const schar* kActiveDefines[]{
#ifdef COMET_VALIDATION_DEBUG_PRINTF_EXT
      "COMET_VALIDATION_DEBUG_PRINTF_EXT",
#endif  // COMET_VALIDATION_DEBUG_PRINTF_EXT
#ifdef COMET_DEBUG_RENDERING
      "COMET_DEBUG_RENDERING",
#endif  // COMET_DEBUG_RENDERING
      nullptr};

  usize actual_count{0};
  while (kActiveDefines[actual_count] != nullptr) {
    ++actual_count;
  }

  count = actual_count;
  return kActiveDefines;
}

bool IsShaderEngineDefineSet(const schar* engine_define,
                             usize engine_define_len) {
  usize count{0};
  const auto** active_defines{GetActiveShaderEngineDefines(count)};

  for (usize i{0}; i < count; ++i) {
    const auto* define{active_defines[i]};

    if (AreStringsEqual(define, GetLength(define), engine_define,
                        engine_define_len)) {
      return true;
    }
  }

  return false;
}

ResourceFile PackShaderResource(const ShaderResource& resource,
                                CompressionMode compression_mode,
                                memory::Allocator* allocator) {
  COMET_ASSERT(allocator != nullptr, "resource::PackShaderResource",
               "allocator is null");
  COMET_ASSERT(resource.type_id == ShaderResource::kResourceTypeId,
               "ShaderResourceHandler::Pack",
               "shader resource type id is invalid", "resource_type_id",
               resource.type_id, "expected_type_id",
               ShaderResource::kResourceTypeId);

  ResourceFile file{};
  file.resource_id = resource.id;
  file.resource_type_id = ShaderResource::kResourceTypeId;
  file.compression_mode = compression_mode;
  file.descr = Array<u8>{allocator};
  file.data = Array<u8>{allocator};

  constexpr auto kResourceIdSize{sizeof(RawResourceId)};
  constexpr auto kResourceTypeIdSize{sizeof(ResourceTypeId)};

  Array<u8> data{allocator};
  data.Resize(kResourceIdSize + kResourceTypeIdSize);

  usize cursor{0};
  auto* buffer{data.GetData()};

  memory::CopyMemory(&buffer[cursor], &resource.id, kResourceIdSize);
  cursor += kResourceIdSize;

  memory::CopyMemory(&buffer[cursor], &resource.type_id, kResourceTypeIdSize);
  cursor += kResourceTypeIdSize;

  COMET_ASSERT(cursor == data.GetSize(), "ShaderResourceHandler::Pack",
               "packed shader resource size mismatch", "cursor", cursor,
               "data_size", data.GetSize());

  const auto size{GetSizeFromDescr(resource.descr)};
  if (!size) return {};
  Array<u8> descriptor{allocator};
  descriptor.Resize(size);
  BinaryWriter writer{descriptor.GetData(), size};
  if (!VisitDescriptor(writer, resource.descr) ||
      !TryPackResourceBlocks(file, descriptor.GetData(), size, data))
    return {};
  return file;
}

bool TryUnpackShaderResource(const ResourceFile& file,
                             memory::Allocator* allocator,
                             ShaderResource* resource) {
  if (!allocator ||
      !resource ||
      file.resource_type_id != ShaderResource::kResourceTypeId)
    return false;
  ShaderResource decoded{};
  ResourcePayload data{allocator};
  constexpr usize kHeaderSize{sizeof(RawResourceId) + sizeof(ResourceTypeId)};
  if (file.data_size != kHeaderSize) return false;
  if (!data.TryRead(file) || !TryReadResourceIdentity(file, data, decoded.id))
    return false;
  decoded.type_id = file.resource_type_id;
  // Account for fixed-size name buffers even when the stored text is empty.
  constexpr usize kStorageFactor{16};
  if (!file.descr_size || file.descr_size > kUSizeMax / kStorageFactor)
    return false;
  Array<u8> descriptor{allocator};
  const u8* bytes{file.descr.GetData()};
  if (file.compression_mode == CompressionMode::Lz4) {
    if (!TryDecompressLz4(file.descr, file.descr_size, descriptor))
      return false;
    bytes = descriptor.GetData();
  }
  BinaryReader reader{bytes, file.descr_size, allocator,
                      file.descr_size * kStorageFactor, file.descr_size};
  if (!VisitDescriptor(reader, decoded.descr) || reader.GetRemainingSize())
    return false;
  *resource = std::move(decoded);
  return true;
}
}  // namespace resource
}  // namespace comet
