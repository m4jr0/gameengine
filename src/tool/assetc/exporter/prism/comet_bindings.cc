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
#include <cstdio>
#include <stdexcept>
////////////////////////////////////////////////////////////////////////////////

#include "asset.h"
#include "comet/core/essentials.h"
#include "comet/data/render/shader_types.h"
#include "comet/data/resource/asset_path.h"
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

bool ValidateAssetRef(const Value& value, std::string& error) {
  const auto& path{std::get<std::string>(value.data)};
  if (path.empty() ||
      resource::IsCanonicalAssetPath(path.data(), path.size())) {
    return true;
  }
  error = "expected a canonical asset-relative path";
  return false;
}

ValueCodec GenerateCometCodec() {
  ValueCodec codec{};
  codec.layouts["comet.TString"] = Container::Utf8;
  codec.layouts["comet.AssetRef"] = prism::schema::NativeCodec{
      .layout = Container::TaggedUtf8, .validate = ValidateAssetRef};
  codec.layouts["comet.resource.ModelNodeName"] = Container::Utf8;
  codec.layouts["comet.render.ShaderName"] =
      prism::schema::BoundedUtf8{render::kShaderNameMaxLen};
  codec.layouts["comet.render.ShaderDefineName"] =
      prism::schema::BoundedUtf8{render::kMaxShaderDefineNameLen};
  codec.layouts["comet.render.ShaderDefineValue"] =
      prism::schema::BoundedUtf8{render::kMaxShaderDefineValueLen};
  codec.layouts["comet.Array"] = Container::Array;
  codec.layouts["comet.StaticArray"] = Container::FixedArray;
  codec.layouts["comet.entity.EntityId"] = PrimitiveType::kU64;
  codec.layouts["comet.animation.FrameIndex"] = PrimitiveType::kU32;
  codec.layouts["comet.animation.AnimationOverrideFlags"] = PrimitiveType::kU8;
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
using Json = nlohmann::json;

// Persist the representation itself. Never use a callback address as a
// cache key, since it can change every time the tool starts.
Json DescribeLayout(const prism::schema::NativeLayout& layout) {
  if (const auto* scalar{std::get_if<PrimitiveType>(&layout)}) {
    const auto name{prism::PrimitiveName(*scalar)};
    if (!name.empty()) return name;
  } else if (const auto* tuple{std::get_if<ScalarTuple>(&layout)}) {
    const auto name{prism::PrimitiveName(tuple->component)};
    if (tuple->count != 0 && !name.empty()) {
      return {"tuple", name, tuple->count};
    }
  } else if (const auto* text{
                 std::get_if<prism::schema::BoundedUtf8>(&layout)}) {
    return {"utf8", text->max_bytes};
  } else {
    switch (std::get<Container>(layout)) {
      case Container::Utf8:
        return "utf8";
      case Container::TaggedUtf8:
        return "tagged_utf8";
      case Container::Array:
        return "array";
      case Container::FixedArray:
        return "fixed_array";
    }
  }
  return nullptr;
}
}  // namespace

Compiler::Compiler() {
  bindings_.codec = GenerateCometCodec();
  RegisterBuiltinExporters();
}

bool Compiler::RegisterLayout(
    std::string_view name, prism::schema::NativeLayout layout) {
  return AddBinding(name, {.layout = layout}, 0);
}

bool Compiler::RegisterCodec(
    std::string_view name, const prism::schema::NativeCodec& native,
    u64 revision) {
  if (revision == 0) {
    std::fprintf(stderr, "A native codec needs a positive revision.\n");
    return false;
  }
  return AddBinding(name, native, revision);
}

bool Compiler::AddBinding(
    std::string_view name, const prism::schema::NativeCodec& native,
    u64 revision) {
  if (frozen_) return false;
  const std::string key{name};
  const auto reject{[&](const char* reason) {
    std::fprintf(
        stderr, "Cannot register Prism codec '%s': %s\n", key.c_str(), reason);
    return false;
  }};
  if (!prism::Metadata::IsValidKey(name) ||
      name.find('.') == std::string_view::npos) {
    return reject("expected a qualified type name");
  }
  if (bindings_.codec.layouts.contains(name)) return reject("duplicate type");
  if ((native.encode == nullptr) != (native.decode == nullptr)) {
    return reject("provide both Encode and Decode");
  }

  const auto* container{std::get_if<Container>(&native.layout)};
  if (native.encode && container && *container != Container::Utf8) {
    return reject("register custom encoding on the element type");
  }
  const auto* tuple{std::get_if<ScalarTuple>(&native.layout)};
  if (tuple && tuple->json_index && revision == 0) {
    return reject("custom component ordering needs a codec revision");
  }
  const auto layout = DescribeLayout(native.layout);
  if (layout.is_null()) return reject("invalid layout");
  bindings_.revisions[key] = {
      {"layout", layout},
      {"revision", revision},
      {"custom_encoding", native.encode != nullptr},
      {"custom_validation", native.validate != nullptr},
  };
  bindings_.codec.layouts.emplace(key, native);
  return true;
}

void TrackCodecs(
    const internal::PrismBindings& bindings,
    const prism::schema::Registry& registry, Json& metadata) {
  // A schema may import other native declarations. Restrict invalidation
  // to assets whose schema set includes a changed registration.
  for (const auto& [name, revision] : bindings.revisions.items()) {
    const auto* type{registry.FindType(name)};
    if (type && type->kind == prism::schema::Kind::External) {
      metadata[kPrismCodecsKey][name] = revision;
    }
  }
}

bool AreCodecsCurrent(
    const internal::PrismBindings& bindings, const Json& metadata) {
  const auto saved{metadata.find(kPrismCodecsKey)};
  if (saved == metadata.end()) return true;
  if (!saved->is_object()) return false;
  for (const auto& [name, revision] : saved->items()) {
    const auto current{bindings.revisions.find(name)};
    if (current == bindings.revisions.end() || *current != revision) {
      return false;
    }
  }
  return true;
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
