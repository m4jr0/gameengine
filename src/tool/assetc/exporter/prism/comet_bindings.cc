// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "exporter/prism/comet_bindings.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <stdexcept>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/data/render/pipeline_types.h"
#include "comet/data/render/shader_types.h"
#include "comet/data/resource/common.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
using prism::PrimitiveType;
using prism::schema::Container;
using prism::schema::ScalarTuple;
using prism::schema::Value;
using prism::schema::ValueCodec;

// Authored rotations use the constructor's w,x,y,z order. Comet archives
// store x,y,z,w independently of the native GLM storage order.
usize QuaternionIndex(usize index) { return (index + 1) % 4; }

struct MathBinding {
  const schar* name;
  ScalarTuple tuple;
  usize matrix_rows{0};
};

constexpr ScalarTuple Vector(usize size) { return {PrimitiveType::kF32, size}; }

constexpr MathBinding kMathBindings[]{
    {"comet.math.Vec2", Vector(2)},
    {"comet.math.Vec3", Vector(3)},
    {"comet.math.Vec4", Vector(4)},
    {"comet.math.S32Vec2", {PrimitiveType::kS32, 2}},
    {"comet.math.S32Vec3", {PrimitiveType::kS32, 3}},
    {"comet.math.S32Vec4", {PrimitiveType::kS32, 4}},
    {"comet.math.Quat", {PrimitiveType::kF32, 4, QuaternionIndex}},
    {"comet.math.Mat2", Vector(4), 2},
    {"comet.math.Mat3", Vector(9), 3},
    {"comet.math.Mat4", Vector(16), 4},
    {"comet.math.Mat2x2", Vector(4), 2},
    {"comet.math.Mat2x3", Vector(6), 3},
    {"comet.math.Mat2x4", Vector(8), 4},
    {"comet.math.Mat3x2", Vector(6), 2},
    {"comet.math.Mat3x3", Vector(9), 3},
    {"comet.math.Mat3x4", Vector(12), 4},
    {"comet.math.Mat4x2", Vector(8), 2},
    {"comet.math.Mat4x3", Vector(12), 3},
    {"comet.math.Mat4x4", Vector(16), 4},
};

Value Construct(
    const MathBinding& binding, const prism::schema::Constructor& ctor) {
  const auto& tuple{binding.tuple};
  const auto& args{ctor.arguments};
  const bool scalar{args.size() == 1};
  if ((binding.matrix_rows && !scalar) ||
      (tuple.json_index && scalar) ||
      (!scalar && args.size() != tuple.count)) {
    throw std::runtime_error("invalid math constructor");
  }

  Value::Array values{};
  values.reserve(tuple.count);
  for (usize i{0}; i < tuple.count; ++i) {
    // Scalar vector constructors broadcast. Matrix constructors set only
    // the diagonal, with components serialized column by column.
    if (binding.matrix_rows &&
        i / binding.matrix_rows != i % binding.matrix_rows) {
      values.push_back(Value{prism::PrimitiveValue{.0f}});
    } else {
      const auto index{tuple.json_index ? tuple.json_index(i) : i};
      values.push_back(Value{args[scalar ? 0 : index]});
    }
  }
  return Value{std::move(values)};
}

Value ResolveDefault(const prism::schema::Property& property) {
  const auto& initial{property.default_value};
  if (const auto* constant{
          std::get_if<const prism::schema::Constant*>(&initial)}) {
    if ((*constant)->name == "comet.entity.kInvalidEntityId" &&
        (*constant)->type->name == "comet.entity.EntityId") {
      return Value{prism::PrimitiveValue{kU64Max}};
    }
    if ((*constant)->name == "comet.animation.kAnimationOverrideFlagBitsNone" &&
        (*constant)->type->name == "comet.animation.AnimationOverrideFlags") {
      return Value{prism::PrimitiveValue{u64{0}}};
    }
    if ((*constant)->name == "comet.render.kDefaultCompareOp" &&
        (*constant)->type->name == "comet.render.CompareOp") {
      return Value{
          prism::PrimitiveValue{static_cast<u64>(render::CompareOp::Less)}};
    }
    throw std::runtime_error("unbound constant " + (*constant)->name);
  }

  const auto& name{property.type.definition->name};
  for (const auto& binding : kMathBindings) {
    if (name == binding.name) {
      return Construct(binding, std::get<prism::schema::Constructor>(initial));
    }
  }
  throw std::runtime_error("unbound constructor for " + name);
}

ValueCodec MakeCodec() {
  ValueCodec codec{};
  codec.layouts["comet.TString"] = Container::Utf8;
  codec.layouts["comet.resource.ModelNodeName"] = Container::Utf8;
  codec.layouts["comet.render.ShaderName"] =
      prism::schema::BoundedUtf8{render::kShaderNameMaxLen};
  codec.layouts["comet.render.ShaderDefineName"] =
      prism::schema::BoundedUtf8{render::kMaxShaderDefineNameLen};
  codec.layouts["comet.render.ShaderDefineValue"] =
      prism::schema::BoundedUtf8{render::kMaxShaderDefineValueLen};
  codec.layouts["comet.render.CullMode"] = PrimitiveType::kS32;
  codec.layouts["comet.render.PrimitiveTopology"] = PrimitiveType::kS32;
  codec.layouts["comet.Array"] = Container::Array;
  codec.layouts["comet.StaticArray"] = Container::FixedArray;
  codec.layouts["comet.entity.EntityId"] = PrimitiveType::kU64;
  codec.layouts["comet.animation.FrameIndex"] = PrimitiveType::kU32;
  codec.layouts["comet.animation.AnimationOverrideFlags"] = PrimitiveType::kU8;
  codec.layouts["comet.render.TextureFormat"] = PrimitiveType::kU32;
  for (const auto* name :
       {"comet.render.ShaderStage", "comet.render.DriverType",
        "comet.render.ShaderVertexLayout", "comet.render.CompareOp",
        "comet.render.ShaderVariableType", "comet.render.ShaderBindingType",
        "comet.render.ShaderBindingScope", "comet.render.ShaderMemoryLayout",
        "comet.render.ShaderImageBindingSemantic", "comet.geometry.MeshType",
        "comet.render.TextureType", "comet.render.TextureRepeatMode",
        "comet.render.TextureFilterMode"}) {
    codec.layouts[name] = PrimitiveType::kU8;
  }
  for (const auto* name :
       {"comet.resource.MaterialResourceId", "comet.resource.ShaderResourceId",
        "comet.resource.TextureResourceId",
        "comet.resource.ShaderModuleResourceId",
        "comet.resource.StaticModelResourceId",
        "comet.resource.SkeletalModelResourceId",
        "comet.resource.SkeletonResourceId",
        "comet.animation.AnimationClipId"}) {
    codec.layouts[name] = PrimitiveType::kU32;
    codec.scalar_defaults[name] = u64{resource::kInvalidRawResourceId};
  }
  for (const auto& binding : kMathBindings) {
    codec.layouts[binding.name] = binding.tuple;
  }
  codec.resolve_default = ResolveDefault;
  return codec;
}
}  // namespace

const ValueCodec& GetCometValueCodec() {
  static const auto codec{MakeCodec()};
  return codec;
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
