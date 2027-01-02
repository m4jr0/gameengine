// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Header. /////////////////////////////////////////////////////////////////////
#include "prism/schema/value.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <bit>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "decode.h"
#include "prism/ascii.h"
#include "prism/concatenate.h"
#include "prism/schema/json.h"

namespace prism {
namespace schema {
std::span<const std::uint8_t> CodecReader::Read(std::size_t count) {
  if (count > Remaining()) throw std::runtime_error("truncated native value");
  const auto data{bytes_.first(count)};
  bytes_ = bytes_.subspan(count);
  return data;
}

void CodecWriter::Write(std::span<const std::uint8_t> bytes) {
  if (bytes.size() > limit_ - size_) {
    throw std::runtime_error("byte limit exceeded");
  }
  if (destination_ && !bytes.empty()) {
    destination_->insert(destination_->end(), bytes.begin(), bytes.end());
  }
  size_ += bytes.size();
}

namespace {
using Bytes = std::vector<std::uint8_t>;
using detail::Json;

constexpr auto kBitsPerByte{std::numeric_limits<std::uint8_t>::digits};

struct Sequence {
  const TypeReference& element;
  std::optional<std::uint64_t> count{};
};

void CheckLength(const LengthConstraints* rules, std::uint64_t size) {
  if (!rules) return;

  if (rules->nonempty && size == 0) {
    throw detail::ConstraintError(
        {ValidationRule::Nonempty, size}, rules->nonempty_message);
  }

  if (rules->max_length && size > *rules->max_length) {
    throw detail::ConstraintError(
        {ValidationRule::MaxLength, size, *rules->max_length},
        rules->max_length_message);
  }
}

void CheckByteLength(const LengthConstraints* rules, std::uint64_t bytes) {
  if (rules && rules->max_length_bytes && bytes > *rules->max_length_bytes) {
    throw detail::ConstraintError(
        {ValidationRule::MaxLengthBytes, bytes, *rules->max_length_bytes},
        rules->max_length_bytes_message);
  }
}

struct Measurement {
  std::uint64_t length{0};
  std::uint64_t bytes{0};
  bool measure_bytes{false};
};

struct Text {
  std::optional<std::size_t> max_bytes{};
  const LengthConstraints* length{nullptr};

  // Check byte limits before copying the payload. Counting code points
  // requires the actual text, even when the binary length is known.
  void CheckBytes(std::uint64_t size) const {
    CheckByteLength(length, size);

    if (max_bytes && size > *max_bytes) {
      throw std::runtime_error("string exceeds native buffer capacity");
    }
  }
};

using Layout = std::variant<PrimitiveType, Text, Sequence, ScalarTuple>;

[[noreturn]] void IncompatibleLayout(const Type& type) {
  throw std::runtime_error(Concatenate("incompatible layout for ", type.name));
}

Layout ResolveContainer(Container container, const TypeReference& reference) {
  const auto& args{reference.arguments};
  switch (container) {
    case Container::Utf8:
      if (args.empty()) return Text{};
      break;
    case Container::TaggedUtf8:
      if (args.size() == 1 && !args[0].value && args[0].definition &&
          args[0].arguments.empty() && !reference.HasConstrainedArguments()) {
        const auto kind{args[0].definition->kind};
        if (kind == Kind::External || kind == Kind::Structure) return Text{};
      }
      break;
    case Container::Array:
      if (args.size() == 1 && !args[0].value) {
        return Sequence{args[0]};
      }
      break;
    case Container::FixedArray:
      if (args.size() == 2 && !args[0].value && args[1].value) {
        if (const auto* count{std::get_if<std::uint64_t>(&*args[1].value)}) {
          return Sequence{args[0], *count};
        }
      }
      break;
  }

  IncompatibleLayout(*reference.definition);
}

void CheckComponents(const Type& type, const ScalarTuple* tuple) {
  if (!type.components) return;

  if (!tuple ||
      tuple->component != type.components->type ||
      tuple->count != type.components->names.size()) {
    throw std::runtime_error(
        Concatenate("incompatible component binding for ", type.name));
  }
}

Layout ResolveExternal(
    const NativeCodec& native, const TypeReference& reference) {
  const auto& type{*reference.definition};
  const auto& binding{native.layout};
  // Keep sequences under Prism's control so element constraints and budgets
  // are always applied, even when individual items have custom encodings.
  if ((native.encode == nullptr) != (native.decode == nullptr) ||
      (native.encode && !reference.arguments.empty()) ||
      (type.is_sized && std::holds_alternative<PrimitiveType>(binding))) {
    IncompatibleLayout(type);
  }
  const auto* tuple{std::get_if<ScalarTuple>(&binding)};
  CheckComponents(type, tuple);

  if (reference.arguments.size() != type.parameters.size()) {
    IncompatibleLayout(type);
  }

  // Only containers can bind generic arguments.
  if (const auto* container{std::get_if<Container>(&binding)}) {
    return ResolveContainer(*container, reference);
  }

  if (!reference.arguments.empty()) IncompatibleLayout(type);
  if (tuple) {
    if (tuple->count == 0) IncompatibleLayout(type);
    return *tuple;
  }

  if (const auto* text{std::get_if<BoundedUtf8>(&binding)}) {
    return Text{text->max_bytes};
  }

  return std::get<PrimitiveType>(binding);
}

struct Budget {
  const ValueCodec& codec;
  std::size_t remaining{codec.max_values};

  void CheckCount(std::uint64_t count) const {
    if (count > remaining) throw std::runtime_error("value limit exceeded");
  }

  void Enter(std::size_t depth) {
    if (depth > codec.max_depth) {
      throw std::runtime_error("depth limit exceeded");
    }

    CheckCount(1);
    --remaining;
  }
};

// Dispatch widths once for both directions. The in-memory integer alternatives
// are always 64 bits, even for narrow wire types.
template <typename F>
decltype(auto) Scalar(PrimitiveType type, F operation) {
  using enum PrimitiveType;
  switch (type) {
    case kBool:
      return operation(bool{});
    case kS8:
      return operation(std::int8_t{});
    case kS16:
      return operation(std::int16_t{});
    case kS32:
      return operation(std::int32_t{});
    case kS64:
      return operation(std::int64_t{});
    case kU8:
      return operation(std::uint8_t{});
    case kU16:
      return operation(std::uint16_t{});
    case kU32:
      return operation(std::uint32_t{});
    case kU64:
      return operation(std::uint64_t{});
    case kF32:
      return operation(float{});
    case kF64:
      return operation(double{});
  }

  throw std::runtime_error("unknown scalar");
}

template <typename T>
using Stored = std::conditional_t<
    std::is_floating_point_v<T> || std::is_same_v<T, bool>, T,
    std::conditional_t<std::is_signed_v<T>, std::int64_t, std::uint64_t>>;

template <typename T>
using Bits = std::conditional_t<
    sizeof(T) == 1, std::uint8_t,
    std::conditional_t<
        sizeof(T) == 2, std::uint16_t,
        std::conditional_t<sizeof(T) == 4, std::uint32_t, std::uint64_t>>>;

struct Reader {
  std::span<const std::uint8_t> bytes;

  std::span<const std::uint8_t> Take(std::uint64_t count) {
    if (count > bytes.size()) throw std::runtime_error("truncated value");

    const auto size{static_cast<std::size_t>(count)};
    const auto result{bytes.first(size)};
    bytes = bytes.subspan(size);

    return result;
  }

  template <typename T>
  T Read() {
    if constexpr (std::is_same_v<T, bool>) {
      const auto data{Take(1)};

      if (data.front() > 1) {
        throw std::runtime_error("invalid boolean");
      }

      return data.front() != 0;
    } else {
      const auto data{Take(sizeof(T))};
      Bits<T> bits{};

      for (std::size_t i{0}; i < data.size(); ++i) {
        bits |= static_cast<Bits<T>>(data[i]) << (kBitsPerByte * i);
      }

      return std::bit_cast<T>(bits);
    }
  }
};

struct Writer {
  std::size_t limit;
  Bytes bytes{};
  bool validate_only{false};

  void Require(std::size_t size) const {
    if (size > limit - bytes.size()) {
      throw std::runtime_error("byte limit exceeded");
    }
  }

  template <typename T>
  void Write(T value) {
    if (validate_only) return;
    Require(sizeof(T));
    const auto bits{std::bit_cast<Bits<T>>(value)};

    for (std::size_t i{0}; i < sizeof(T); ++i) {
      bytes.push_back(static_cast<std::uint8_t>(bits >> (kBitsPerByte * i)));
    }
  }

  void WriteScalar(PrimitiveType type, const PrimitiveValue& literal) {
    Scalar(type, [&](auto sample) {
      using T = decltype(sample);

      const auto* value{std::get_if<Stored<T>>(&literal)};
      if (!value) {
        throw std::runtime_error(Concatenate("expected ", PrimitiveName(type)));
      }

      if constexpr (std::is_same_v<T, bool>) {
        Write(static_cast<std::uint8_t>(*value));
      } else {
        if constexpr (std::is_integral_v<T>) {
          if (!std::in_range<T>(*value)) {
            throw std::runtime_error("integer out of range");
          }
        }

        Write(static_cast<T>(*value));
      }
    });
  }
};

// UTF-8 byte layouts. Each x contributes one bit to the code point.
//   0xxxxxxx
//   110xxxxx 10xxxxxx
//   1110xxxx 10xxxxxx 10xxxxxx
//   11110xxx 10xxxxxx 10xxxxxx 10xxxxxx
constexpr std::uint8_t kFirstTwoByteLead{0xc2};
constexpr std::uint8_t kFirstThreeByteLead{0xe0};
constexpr std::uint8_t kFirstFourByteLead{0xf0};
constexpr std::uint8_t kLastFourByteLead{0xf4};
constexpr std::uint8_t kSurrogateLead{0xed};
constexpr std::uint8_t kThreeByteBoundary{0xa0};
constexpr std::uint8_t kFourByteBoundary{0x90};
constexpr std::uint8_t kPrefixMask{0b11000000};
constexpr std::uint8_t kContinuation{0b10000000};

std::size_t ContinuationCount(std::uint8_t lead) {
  // C0 and C1 could only encode ASCII using two bytes. Leads above F4
  // would exceed the Unicode limit even with the smallest continuation.
  if (lead < kFirstTwoByteLead || lead > kLastFourByteLead) {
    throw std::runtime_error("invalid UTF-8");
  }

  if (lead < kFirstThreeByteLead) return 1;
  if (lead < kFirstFourByteLead) return 2;
  return 3;
}

void CheckUtf8Prefix(std::uint8_t lead, std::uint8_t second) {
  // These two bytes suffice to enforce the boundaries without decoding
  // the entire code point. All other leads accept any continuation byte.

  // Case: overlong encoding. U+0800 starts at E0 A0 80 and U+10000
  // starts at F0 90 80 80. Smaller values require fewer bytes.
  if ((lead == kFirstThreeByteLead && second < kThreeByteBoundary) ||
      (lead == kFirstFourByteLead && second < kFourByteBoundary)) {
    throw std::runtime_error("invalid UTF-8 code point");
  }

  // Case: UTF-16 surrogates (U+D800..U+DFFF) or above U+10FFFF.
  if ((lead == kSurrogateLead && second >= kThreeByteBoundary) ||
      (lead == kLastFourByteLead && second >= kFourByteBoundary)) {
    throw std::runtime_error("invalid UTF-8 code point");
  }
}

std::uint64_t CountCodePoints(std::string_view text) {
  std::uint64_t length{0};
  while (!text.empty()) {
    ++length;
    const auto lead{static_cast<std::uint8_t>(text.front())};
    text.remove_prefix(1);
    if (ascii::IsAscii(lead)) continue;

    const auto count{ContinuationCount(lead)};
    if (text.size() < count) {
      throw std::runtime_error("truncated UTF-8");
    }

    CheckUtf8Prefix(lead, static_cast<std::uint8_t>(text.front()));
    for (const auto byte : text.substr(0, count)) {
      if ((byte & kPrefixMask) != kContinuation) {
        throw std::runtime_error("invalid UTF-8 continuation");
      }
    }

    text.remove_prefix(count);
  }

  return length;
}

// Both binary input and authored JSON produce fully populated, owned values.
// Only supplied objects enforce key presence.
// A missing optional object receives its complete default.
// An explicit null is invalid.
struct Builder {
  Value& output;
  const Json* AuthoredFields() const { return json; }
  const Value& Record() const { return output; }
  Reader* binary{nullptr};
  const Json* json{nullptr};

  static const PrimitiveValue& ParseMember(
      const Enumeration& definition, const Json& item) {
    const auto& spelling{detail::Text(item)};

    for (const auto& member : definition.members) {
      if (!member.is_reserved && member.GetAuthoredName() == spelling) {
        return member.value;
      }
    }

    throw std::runtime_error(Concatenate("unknown enum spelling ", spelling));
  }

  static std::uint64_t ParseFlags(
      const Enumeration& definition, const Json& list) {
    if (!list.is_array()) throw std::runtime_error("expected flag array");

    std::uint64_t bits{0};

    for (const auto& item : list) {
      const auto flag{std::get<std::uint64_t>(ParseMember(definition, item))};

      if ((bits & flag) != 0 || (flag == 0 && list.size() != 1)) {
        throw std::runtime_error("duplicate or conflicting flags");
      }

      bits |= flag;
    }

    return bits;
  }

  void Enum(const Enumeration& definition) {
    if (binary) {
      Number(definition.underlying);
      return;
    }

    if (!json) {
      output.data = definition.is_flags ? PrimitiveValue{std::uint64_t{0}}
                                        : definition.DefaultMember()->value;
      return;
    }

    if (definition.is_flags) {
      output.data = PrimitiveValue{ParseFlags(definition, *json)};
    } else {
      output.data = ParseMember(definition, *json);
    }
  }

  void Number(PrimitiveType type) {
    if (json) {
      output.data = detail::DecodeLiteral(*json, type);
      return;
    }

    output.data = Scalar(type, [&](auto sample) -> PrimitiveValue {
      using T = decltype(sample);
      return static_cast<Stored<T>>(binary ? binary->Read<T>() : T{});
    });
  }

  Measurement String(Text layout) {
    std::string_view text{};
    if (binary) {
      const auto size{binary->Read<std::uint64_t>()};
      layout.CheckBytes(size);
      const auto bytes{binary->Take(size)};
      if (!bytes.empty()) {
        text = {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
      }
    } else {
      if (json) text = detail::Text(*json);
      layout.CheckBytes(text.size());
    }

    const auto count{CountCodePoints(text)};
    CheckLength(layout.length, count);
    output.data.emplace<std::string>(text);
    return {count, text.size()};
  }

  void BeginObject(const Type& type) {
    if (json) {
      for (const auto& [key, field] : json->get_ref<const Json::object_t&>()) {
        if (std::ranges::none_of(
                type.properties, [&](const Property& property) {
                  return property.GetAuthoredName() == key;
                })) {
          throw std::runtime_error(Concatenate("unknown property ", key));
        }
      }
    }

    output.data.emplace<Value::Object>();
  }

  std::uint64_t Count(std::optional<std::uint64_t> fixed) {
    output.data.emplace<Value::Array>();

    if (binary) return fixed ? *fixed : binary->Read<std::uint64_t>();

    return json ? json->get_ref<const Json::array_t&>().size()
                : fixed.value_or(0);
  }

  Builder Component(const ScalarTuple& tuple, std::size_t i) {
    return Element(json && tuple.json_index ? tuple.json_index(i) : i);
  }

  Builder Element(std::size_t i) {
    auto& child{std::get<Value::Array>(output.data).emplace_back()};
    return {
        .output = child,
        .binary = binary,
        .json = json ? &json->at(i) : nullptr,
    };
  }
};

struct Encoder {
  const Value& value;
  Writer& writer;
  const Json* AuthoredFields() const { return nullptr; }
  const Value& Record() const { return value; }

  template <typename T>
  const T& Require() const {
    const auto* result{std::get_if<T>(&value.data)};
    if (!result) {
      throw std::runtime_error("incorrect value kind");
    }

    return *result;
  }

  void Number(PrimitiveType type) const {
    writer.WriteScalar(type, Require<PrimitiveValue>());
  }

  Measurement String(Text layout) const {
    const auto& text{Require<std::string>()};
    layout.CheckBytes(text.size());
    const auto count{CountCodePoints(text)};
    CheckLength(layout.length, count);

    if (writer.validate_only) return {count, text.size()};
    writer.Write<std::uint64_t>(text.size());
    writer.Require(text.size());

    writer.bytes.insert(writer.bytes.end(), text.begin(), text.end());
    return {count, text.size()};
  }

  void BeginObject(const Type& type) const {
    if (Require<Value::Object>().size() != type.properties.size()) {
      throw std::runtime_error("incorrect property count");
    }
  }

  std::uint64_t Count(std::optional<std::uint64_t> fixed) const {
    const auto count{Require<Value::Array>().size()};
    if (!fixed) writer.Write<std::uint64_t>(count);
    return count;
  }

  Encoder Component(const ScalarTuple&, std::size_t i) const {
    return Element(i);
  }

  Encoder Element(std::size_t i) const {
    return {
        .value = Require<Value::Array>()[i],
        .writer = writer,
    };
  }
};

class Traversal {
 public:
  explicit Traversal(const ValueCodec& codec) : budget_{codec} {}

  template <typename Cursor>
  void Visit(
      const TypeReference& reference, Cursor cursor, std::size_t depth = 0,
      Measurement* measured = nullptr) {
    budget_.Enter(depth);
    const auto& type{*reference.definition};
    if (type.enumeration) {
      VisitEnum(*type.enumeration, cursor);
      MeasureScalar(type.enumeration->underlying);
      return;
    }

    if (type.primitive) {
      VisitLayout(reference, *type.primitive, cursor, depth, measured);
      return;
    }
    if (type.kind == Kind::Structure) {
      VisitRecord(type, cursor, depth);
      return;
    }

    const auto& bindings{budget_.codec.layouts};
    const auto it{bindings.find(type.name)};
    if (it == bindings.end()) {
      throw std::runtime_error(Concatenate("missing layout for ", type.name));
    }

    const auto& native{it->second};
    const auto layout{ResolveExternal(native, reference)};
    if (native.encode) {
      VisitCustom(native, reference, layout, cursor, depth, measured);
    } else {
      VisitLayout(reference, layout, cursor, depth, measured);
      ValidateNative(native, type, cursor.Record());
    }
  }

  template <typename Cursor>
  void VisitLayout(
      const TypeReference& reference, const Layout& layout, Cursor cursor,
      std::size_t depth, Measurement* measured) {
    const auto& type{*reference.definition};
    const auto* length{std::get_if<LengthConstraints>(&reference.constraints)};

    // Validate at every use of a type, including sequence elements.
    // Encoders already have a value. Builders have to read it first.
    if constexpr (std::is_same_v<Cursor, Encoder>) {
      CheckNumber(type, reference.constraints, cursor.Record(), layout);
    }

    if (const auto* scalar{std::get_if<PrimitiveType>(&layout)}) {
      if (length || measured) {
        throw std::runtime_error("scalar layout has no length");
      }
      VisitScalar(type, *scalar, cursor);
      MeasureScalar(*scalar);
    } else if (const auto* tuple{std::get_if<ScalarTuple>(&layout)}) {
      VisitTuple(*tuple, cursor, depth, length, measured);
    } else if (const auto* sequence{std::get_if<Sequence>(&layout)}) {
      VisitSequence(*sequence, cursor, depth, length, measured);
    } else {
      auto text{std::get<Text>(layout)};
      text.length = length;
      const auto metrics{cursor.String(text)};
      if (measured) *measured = metrics;
      if (measuring_) {
        AddBytes(sizeof(std::uint64_t));
        AddBytes(metrics.bytes);
      }
    }

    if constexpr (std::is_same_v<Cursor, Builder>) {
      CheckNumber(type, reference.constraints, cursor.Record(), layout);
    }
  }

  template <typename Operation>
  bool Run(
      const Type& type, std::string& error, ValidationDiagnostic* diagnostic,
      Operation operation) {
    if (diagnostic) diagnostic->Clear();

    try {
      operation(TypeReference{.definition = &type});
    } catch (const detail::ConstraintError& exception) {
      if (diagnostic) {
        diagnostic->violation = exception.violation;
        diagnostic->Prepend(suffix_);
        diagnostic->Prepend(type.name);
      }

      error = Concatenate(type.name, suffix_, ": ", exception.what());
      return false;
    } catch (const std::exception& exception) {
      error = Concatenate(type.name, suffix_, ": ", exception.what());
      return false;
    }

    error.clear();
    return true;
  }

 private:
  [[noreturn]] static void CallbackError(
      const Type& type, std::string_view operation, const std::string& error) {
    throw std::runtime_error(Concatenate(
        type.name, " ", operation, " failed", error.empty() ? "" : ": ",
        error));
  }

  static void ValidateNative(
      const NativeCodec& native, const Type& type, const Value& value) {
    if (!native.validate) return;
    std::string error{};
    if (!native.validate(value, error)) {
      CallbackError(type, "validation", error);
    }
  }

  std::size_t DecodeNative(
      const NativeCodec& native, const Type& type, Builder cursor) const {
    auto& bytes{cursor.binary->bytes};
    CodecReader reader{bytes, remaining_text_};
    std::string error{};
    if (!native.decode(reader, cursor.output, error)) {
      CallbackError(type, "decoding", error);
    }

    const auto consumed{bytes.size() - reader.Remaining()};
    bytes = bytes.subspan(consumed);
    return consumed;
  }

  std::size_t EncodeNative(
      const NativeCodec& native, const Type& type, const Value& value,
      Bytes* destination) const {
    const auto used{destination ? destination->size() : 0};
    CodecWriter writer{budget_.codec.max_bytes - used, destination};
    std::string error{};
    if (!native.encode(value, writer, error)) {
      CallbackError(type, "encoding", error);
    }
    return writer.Size();
  }

  template <typename Cursor>
  void VisitCustom(
      const NativeCodec& native, const TypeReference& reference,
      const Layout& layout, Cursor cursor, std::size_t depth,
      Measurement* measured) {
    const auto& type{*reference.definition};
    // A field's own limits describe its logical layout. Enclosing arrays
    // count the actual wire bytes, including any custom framing.
    const bool outer{measuring_};
    measuring_ = false;
    Writer check{.limit = budget_.codec.max_bytes, .validate_only = true};
    if constexpr (std::is_same_v<Cursor, Builder>) {
      if (cursor.binary) {
        const auto consumed{DecodeNative(native, type, cursor)};
        if (outer) AddBytes(consumed);
        // Check the decoder's output against the declared logical type.
        VisitLayout(
            reference, layout, Encoder{cursor.output, check}, depth, measured);
      } else {
        VisitLayout(reference, layout, cursor, depth, measured);
      }
    } else {
      VisitLayout(
          reference, layout, Encoder{cursor.value, check}, depth, measured);
    }
    measuring_ = outer;

    const auto& value{cursor.Record()};
    if (const auto* text{std::get_if<std::string>(&value.data)}) {
      if (text->size() > remaining_text_) {
        throw std::runtime_error("native text byte limit exceeded");
      }
      remaining_text_ -= text->size();
    }
    ValidateNative(native, type, value);

    if constexpr (std::is_same_v<Cursor, Encoder>) {
      const auto size{EncodeNative(native, type, value, &cursor.writer.bytes)};
      if (outer) AddBytes(size);
    } else if (outer && !cursor.binary) {
      // JSON and default values have no wire bytes to count yet.
      AddBytes(EncodeNative(native, type, value, nullptr));
    }
  }

  // Measure only while inside a byte-limited sequence. The same traversal
  // handles JSON (including omitted defaults), binary input and encoding.
  void AddBytes(std::uint64_t size) {
    if (size > std::numeric_limits<std::uint64_t>::max() - offset_) {
      throw std::runtime_error("encoded size overflow");
    }

    offset_ += size;
  }

  void MeasureScalar(PrimitiveType type) {
    if (measuring_) AddBytes(ScalarSize(type));
  }

  static std::uint64_t ScalarSize(PrimitiveType type) {
    return Scalar(type, [](auto number) {
      return std::is_same_v<decltype(number), bool> ? std::size_t{1}
                                                    : sizeof(number);
    });
  }

  template <typename Cursor>
  static void VisitEnum(const Enumeration& definition, Cursor& cursor) {
    if constexpr (std::is_same_v<Cursor, Builder>) {
      cursor.Enum(definition);
    }

    const auto& number{std::get<PrimitiveValue>(cursor.Record().data)};
    if (!definition.AcceptsValue(number)) {
      const auto rule{
          definition.is_flags ? ValidationRule::Flags
                              : ValidationRule::EnumMember};
      std::visit(
          [rule](auto actual) {
            throw detail::ConstraintError({rule, actual}, {});
          },
          number);
    }

    if constexpr (std::is_same_v<Cursor, Encoder>) {
      cursor.Number(definition.underlying);
    }
  }

  template <typename Cursor>
  void VisitScalar(const Type& type, PrimitiveType scalar, Cursor& cursor) {
    if constexpr (std::is_same_v<Cursor, Builder>) {
      if (!cursor.binary && !cursor.json && type.kind == Kind::External) {
        const auto& defaults{budget_.codec.scalar_defaults};
        const auto it{defaults.find(type.name)};
        if (it != defaults.end()) {
          cursor.output.data = it->second;
          return;
        }
      }
    }

    cursor.Number(scalar);
  }

  template <typename Cursor>
  void VisitTuple(
      const ScalarTuple& tuple, Cursor& cursor, std::size_t depth,
      const LengthConstraints* length, Measurement* measured) {
    if (cursor.Count(tuple.count) != tuple.count) {
      throw std::runtime_error("incorrect component count");
    }

    CheckLength(length, tuple.count);
    budget_.CheckCount(tuple.count);
    if (measured) measured->length = tuple.count;
    if ((measured && measured->measure_bytes) ||
        measuring_ ||
        (length && length->max_length_bytes)) {
      const auto width{ScalarSize(tuple.component)};
      if (tuple.count > std::numeric_limits<std::uint64_t>::max() / width) {
        throw std::runtime_error("encoded size overflow");
      }
      const auto bytes{tuple.count * width};
      CheckByteLength(length, bytes);
      if (measured) measured->bytes = bytes;
      if (measuring_) AddBytes(bytes);
    }

    for (std::size_t i{0}; i < tuple.count; ++i) {
      budget_.Enter(depth + 1);
      cursor.Component(tuple, i).Number(tuple.component);
    }
  }

  template <typename Cursor>
  void VisitRecord(const Type& record, Cursor& cursor, std::size_t depth) {
    cursor.BeginObject(record);

    // A guard may read a later field. Retain only the measurements needed
    // after decoding, without walking a sequence or UTF-8 string twice.
    std::vector<Measurement> measurements{};
    for (const auto& property : record.properties) {
      try {
        Measurement* measured{nullptr};
        if (property.measurement != GuardMeasurement::None) {
          measured = &measurements.emplace_back();
          measured->measure_bytes =
              property.measurement == GuardMeasurement::LengthAndBytes;
        }
        Field(property, cursor, depth + 1, measured);
      } catch (...) {
        suffix_.insert(0, Concatenate(".", property.name));
        throw;
      }
    }

    CheckRelationships(
        record, cursor.Record(), cursor.AuthoredFields(), measurements);
  }

  template <typename Cursor>
  void VisitSequence(
      const Sequence& sequence, Cursor& cursor, std::size_t depth,
      const LengthConstraints* length, Measurement* measured) {
    const auto count{cursor.Count(sequence.count)};
    if (sequence.count && count != *sequence.count) {
      throw std::runtime_error("incorrect fixed array length");
    }

    CheckLength(length, count);
    budget_.CheckCount(count);

    // Only the enclosing array pays for this array's count prefix.
    const bool outer{measuring_};
    if (outer && !sequence.count) AddBytes(sizeof(std::uint64_t));
    const auto start{offset_};
    measuring_ = outer ||
                 (measured && measured->measure_bytes) ||
                 (length && length->max_length_bytes);

    for (std::size_t i{0}; i < count; ++i) {
      try {
        Visit(sequence.element, cursor.Element(i), depth + 1);
      } catch (...) {
        suffix_.insert(0, Concatenate("[", std::to_string(i), "]"));
        throw;
      }
    }

    measuring_ = outer;
    if (measured) *measured = {count, offset_ - start};
    CheckByteLength(length, offset_ - start);
  }

  static void CheckComparisons(
      const Property& field, const std::vector<PropertyRelation>& relations,
      const Value::Object& fields) {
    if (relations.empty()) return;
    const auto& value{std::get<PrimitiveValue>(fields.at(field.name).data)};
    for (const auto& relation : relations) {
      const auto& reference{
          std::get<PrimitiveValue>(fields.at(relation.other).data)};
      if (relation.Accepts(value, reference)) continue;

      std::visit(
          [&](auto actual) {
            const auto bound{std::get<decltype(actual)>(reference)};
            throw detail::ConstraintError(
                {relation.kind->rule, actual, bound, relation.other},
                relation.message);
          },
          value);
    }
  }

  void CheckGuardedValue(
      const Property& field, const TypeConstraints& rules, const Value& value,
      const Measurement* measured) {
    if (std::holds_alternative<std::monostate>(rules)) return;

    if (const auto* length{std::get_if<LengthConstraints>(&rules)}) {
      if (!measured) throw std::runtime_error("missing container measurement");
      // Text checks bytes first. Sequences check the count before elements.
      const bool text{std::holds_alternative<std::string>(value.data)};
      if (text) CheckByteLength(length, measured->bytes);
      CheckLength(length, measured->length);
      if (!text) CheckByteLength(length, measured->bytes);
      return;
    }

    const auto& type{*field.type.definition};
    const auto layout{
        type.primitive
            ? Layout{*type.primitive}
            : ResolveExternal(budget_.codec.layouts.at(type.name), field.type)};
    CheckNumber(type, rules, value, layout);
  }

  void CheckRelationships(
      const Type& type, const Value& record, const Json* authored,
      const std::vector<Measurement>& measurements) {
    const auto& fields{std::get<Value::Object>(record.data)};
    const auto lookup{[&](const std::string& name) {
      return &std::get<PrimitiveValue>(fields.at(name).data);
    }};

    std::size_t next{0};
    for (const auto& field : type.properties) {
      if (field.relations.empty() && field.conditional.empty()) continue;
      const auto* measured{
          field.measurement == GuardMeasurement::None
              ? nullptr
              : &measurements.at(next++)};

      try {
        CheckComparisons(field, field.relations, fields);
        for (const auto& group : field.conditional) {
          if (!group.condition.Evaluate(lookup).value()) continue;
          if (authored &&
              group.required &&
              !authored->contains(field.GetAuthoredName())) {
            throw detail::ConstraintError(
                {ValidationRule::Required, false}, *group.required);
          }

          CheckGuardedValue(
              field, group.constraints, fields.at(field.name), measured);
          CheckComparisons(field, group.relations, fields);
        }
      } catch (...) {
        suffix_.insert(0, Concatenate(".", field.name));
        throw;
      }
    }
  }

  void CheckNumber(
      const Type& type, const TypeConstraints& rules, const Value& value,
      const Layout& layout) {
    if (std::holds_alternative<std::monostate>(rules) ||
        std::holds_alternative<LengthConstraints>(rules)) {
      return;
    }

    const auto& components{type.components};
    if (!components) {
      if (const auto* number{std::get_if<PrimitiveValue>(&value.data)}) {
        detail::CheckNumeric(rules, *number);
      }

      return;
    }

    const auto& tuple{std::get<ScalarTuple>(layout)};
    const auto& values{std::get<Value::Array>(value.data)};
    if (values.size() != tuple.count) {
      throw std::runtime_error("incorrect component count");
    }

    for (std::size_t i{0}; i < tuple.count; ++i) {
      try {
        detail::CheckNumeric(rules, std::get<PrimitiveValue>(values[i].data));
      } catch (...) {
        const auto member{tuple.json_index ? tuple.json_index(i) : i};
        suffix_.insert(0, Concatenate(".", components->names.at(member)));
        throw;
      }
    }
  }

  void Field(
      const Property& property, Encoder cursor, std::size_t depth,
      Measurement* measured) {
    const auto& fields{cursor.Require<Value::Object>()};
    const auto it{fields.find(property.name)};
    if (it == fields.end()) throw std::runtime_error("missing property");

    Visit(property.type, Encoder{it->second, cursor.writer}, depth, measured);
  }

  void Field(
      const Property& property, Builder cursor, std::size_t depth,
      Measurement* measured) {
    auto& child{std::get<Value::Object>(cursor.output.data)[property.name]};
    const Json* field{nullptr};

    if (cursor.json) {
      const auto& key{property.GetAuthoredName()};
      const auto it{cursor.json->find(key)};
      if (it != cursor.json->end()) {
        field = &*it;
      } else if (property.authoring.is_required) {
        throw std::runtime_error(Concatenate("missing required field ", key));
      }
    }

    const auto& initial{property.default_value};

    if (cursor.binary ||
        field ||
        std::holds_alternative<std::monostate>(initial)) {
      Visit(
          property.type, Builder{child, cursor.binary, field}, depth, measured);
    } else if (const auto* literal{std::get_if<PrimitiveValue>(&initial)}) {
      budget_.Enter(depth);
      detail::CheckNumeric(property.type.constraints, *literal);
      child.data = *literal;
      const auto& type{*property.type.definition};
      MeasureScalar(
          type.enumeration ? type.enumeration->underlying : *type.primitive);
    } else {
      if (!budget_.codec.resolve_default) {
        throw std::runtime_error("unresolved native default");
      }

      child = budget_.codec.resolve_default(property);
      // Validate the consumer's result using the same rules as authored data.
      Writer check{
          .limit = budget_.codec.max_bytes,
      };

      Visit(
          property.type,
          Encoder{
              .value = child,
              .writer = check,
          },
          depth, measured);
    }
  }

  Budget budget_;
  std::size_t remaining_text_{budget_.codec.max_bytes};
  bool measuring_{false};
  std::uint64_t offset_{0};
  // Only populated when unwinding a failed traversal.
  std::string suffix_{};
};
}  // namespace

bool ValueCodec::GenerateDefault(
    const Type& type, Value& output, std::string& error,
    ValidationDiagnostic* diagnostic) const {
  Traversal traversal{*this};

  return traversal.Run(type, error, diagnostic, [&](const TypeReference& root) {
    Value next{};
    traversal.Visit(root, Builder{next});
    output = std::move(next);
  });
}

bool ParseJsonValue(
    const ValueCodec& codec, const Type& type, const nlohmann::json& json,
    Value& output, std::string& error, ValidationDiagnostic* diagnostic) {
  Traversal traversal{codec};

  return traversal.Run(type, error, diagnostic, [&](const TypeReference& root) {
    Value next{};
    traversal.Visit(root, Builder{next, nullptr, &json});
    output = std::move(next);
  });
}

bool ValueCodec::Parse(
    const Type& type, std::string_view json, Value& output, std::string& error,
    ValidationDiagnostic* diagnostic) const {
  try {
    if (json.size() > max_bytes) {
      throw std::runtime_error("byte limit exceeded");
    }

    const auto document = detail::ParseJson(json, max_values);
    return ParseJsonValue(*this, type, document, output, error, diagnostic);
  } catch (const std::exception& exception) {
    if (diagnostic) diagnostic->Clear();
    error = Concatenate(type.name, ": ", exception.what());
    return false;
  }
}

bool ValueCodec::Serialize(
    const Type& type, const Value& value, Bytes& output, std::string& error,
    ValidationDiagnostic* diagnostic) const {
  Traversal traversal{*this};

  return traversal.Run(type, error, diagnostic, [&](const TypeReference& root) {
    Writer writer{max_bytes};
    traversal.Visit(root, Encoder{value, writer});
    output = std::move(writer.bytes);
  });
}

bool ValueCodec::Deserialize(
    const Type& type, std::span<const std::uint8_t> bytes, Value& output,
    std::string& error, ValidationDiagnostic* diagnostic) const {
  Traversal traversal{*this};

  return traversal.Run(type, error, diagnostic, [&](const TypeReference& root) {
    if (bytes.size() > max_bytes) {
      throw std::runtime_error("byte limit exceeded");
    }

    Reader reader{bytes};
    Value next{};
    traversal.Visit(root, Builder{next, &reader});

    if (!reader.bytes.empty()) {
      throw std::runtime_error("trailing bytes");
    }

    output = std::move(next);
  });
}
}  // namespace schema
}  // namespace prism
