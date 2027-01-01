// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "cpp_writer.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <charconv>
#include <limits>
#include <ostream>
#include <set>
#include <type_traits>
////////////////////////////////////////////////////////////////////////////////

#include "cpp_names.h"
#include "prism/ascii.h"
#include "prism/generator/cpp/cpp_generator.h"

namespace prism {
namespace {
constexpr std::string_view kHeaderMarker{PRISM_CPP_MARKER "\n"};
}  // namespace

bool CppHeaderGenerator::OwnsOutput(std::string_view content) const {
  return content.starts_with(kHeaderMarker);
}

namespace cpp_detail {
namespace {
// An octal digit encodes three bits. Split each byte from most to least
// significant, padding the first group with a zero.
//
//   byte         11 000 011    (0xC3)
//   groups      011 000 011
//   octal         3   0   3    (the C++ escape is \303)
//
// C++ consumes at most three octal digits.
// Always emit all three so a following digit cannot become part of this escape.
void WriteOctalEscape(unsigned char byte, std::ostream& out) {
  constexpr unsigned kBitsPerDigit{3};
  constexpr unsigned kDigitMask{(1u << kBitsPerDigit) - 1};
  out << '\\' << (byte >> (2 * kBitsPerDigit))
      << ((byte >> kBitsPerDigit) & kDigitMask) << (byte & kDigitMask);
}
}  // namespace

void WriteString(std::ostream& out, std::string_view text) {
  out << '"';

  for (unsigned char c : text) {
    if (ascii::IsPrintable(c) && c != '"' && c != '\\') {
      out << static_cast<char>(c);
    } else {
      WriteOctalEscape(c, out);
    }
  }

  out << '"';
}

std::string GenerateIncludeGuard(std::string_view path) {
  constexpr std::string_view kPrefix{"PRISM_"};
  std::string guard{};
  guard.reserve(path.size() + kPrefix.size() + 1);

  for (const char c : path) {
    if (ascii::IsLetter(c) || ascii::IsDigit(c)) {
      guard += ascii::ToUpper(c);
    } else if (!guard.empty() && guard.back() != '_') {
      guard += '_';
    }
  }

  if (guard.empty() || ascii::IsDigit(guard.front())) {
    guard.insert(0, kPrefix);
  }

  if (guard.back() != '_') guard += '_';
  return guard;
}

void WriteHeader(
    std::string_view guard, const CppBindings& bindings, std::ostream& output) {
  output << kHeaderMarker;
  // Always keep the ownership marker first, even when the license changes.
  std::string_view license{bindings.license};

  while (!license.empty()) {
    const auto end{license.find('\n')};
    output << "// " << license.substr(0, end) << '\n';

    if (end == std::string_view::npos) break;

    license.remove_prefix(end + 1);
  }

  output << "#ifndef " << guard << '\n' << "#define " << guard << "\n\n";

  for (const auto& include : bindings.includes) {
    output << "#include " << include << '\n';
  }

  if (bindings.comet_reflection) {
    output << "#include \"comet/core/reflection/reflection_traits.h\"\n";
  }

  if (!bindings.includes.empty() || bindings.comet_reflection) output << '\n';
}

void WriteNamespaceOpening(
    std::span<const std::string> segments, std::ostream& output) {
  for (const auto& segment : segments) {
    output << "namespace " << segment << " {\n";
  }
}

void WriteNamespaceClosing(
    std::span<const std::string> segments, std::ostream& output) {
  for (auto it = segments.rbegin(); it != segments.rend(); ++it) {
    output << "}  // namespace " << *it << '\n';
  }
}

namespace {
template <typename T>
void WriteFloatingDefault(T value, std::ostream& output) {
  constexpr std::size_t kFloatingBufferSize{128};
  char buffer[kFloatingBufferSize]{};
  const auto result{std::to_chars(buffer, buffer + sizeof(buffer), value)};

  if (result.ec != std::errc{}) {
    output.setstate(std::ios::failbit);
    return;
  }

  const std::string_view spelling{
      buffer, static_cast<std::size_t>(result.ptr - buffer)};

  output << spelling;

  if (spelling.find_first_of(".eE") == std::string_view::npos) {
    output << ".0";
  }

  if constexpr (std::is_same_v<T, float>) {
    output << 'f';
  }
}

void WriteSignedDefault(std::int64_t value, std::ostream& output) {
  using Limits = std::numeric_limits<std::int64_t>;
  if (value == Limits::min()) {
    // C++ parses the minus sign separately.
    // The positive literal 2^63 cannot fit in a signed 64-bit long long, so
    // spell -2^63 as -MAX - 1.
    output << "(-" << Limits::max() << "LL - 1LL)";
  } else {
    output << value << "LL";
  }
}

void WriteUnsignedDefault(std::uint64_t value, std::ostream& output) {
  output << value << "ULL";
}

void WriteBoolDefault(bool value, std::ostream& output) {
  output << (value ? "true" : "false");
}

void WriteConstructorDefault(
    const ConstructorDefault& literal, const CppBindings& bindings,
    std::ostream& output) {
  output << bindings.native_types.at(QualifiedName(literal.type)).type << '(';

  for (std::size_t i{0}; i < literal.arguments.size(); ++i) {
    if (i != 0) output << ", ";

    output << "static_cast<" << bindings.types.at(literal.parameter_types[i])
           << ">(";

    std::visit(
        [&](const auto& argument) {
          WriteDefault(DefaultValue{argument}, bindings, output);
        },
        literal.arguments[i]);

    output << ')';
  }

  output << ')';
}

void WriteConstantDefault(
    const DeclaredConstant& literal, const CppBindings& bindings,
    std::ostream& output) {
  output << bindings.native_constants.at(QualifiedName(literal)).type;
}
}  // namespace

void WriteDefault(
    const DefaultValue& value, const CppBindings& bindings,
    std::ostream& output) {
  std::visit(
      [&output, &bindings](const auto& literal) {
        using T = std::remove_cvref_t<decltype(literal)>;

        if constexpr (std::is_same_v<T, ConstructorDefault>) {
          WriteConstructorDefault(literal, bindings, output);
        } else if constexpr (std::is_same_v<T, DeclaredConstant>) {
          WriteConstantDefault(literal, bindings, output);
        } else if constexpr (std::is_same_v<T, bool>) {
          WriteBoolDefault(literal, output);
        } else if constexpr (std::is_same_v<T, std::int64_t>) {
          WriteSignedDefault(literal, output);
        } else if constexpr (std::is_same_v<T, std::uint64_t>) {
          WriteUnsignedDefault(literal, output);
        } else if constexpr (std::is_floating_point_v<T>) {
          WriteFloatingDefault(literal, output);
        }
      },
      value);
}

namespace {
void WriteType(
    const TypeReference& type, const CppBindings& bindings,
    std::ostream& output) {
  if (const auto* primitive{std::get_if<PrimitiveType>(&type.definition)}) {
    output << bindings.types.at(*primitive);
    return;
  }

  const auto& declared{std::get<DeclaredType>(type.definition)};
  if (declared.is_external) {
    output << bindings.native_types.at(QualifiedName(declared)).type;
  } else {
    output << "::";

    for (const auto& segment : declared.namespace_segments) {
      output << segment << "::";
    }

    output << declared.name;
  }

  if (!type.arguments.empty()) {
    output << '<';

    for (std::size_t i{0}; i < type.arguments.size(); ++i) {
      if (i != 0) output << ", ";
      const auto& argument{type.arguments[i]};

      if (argument.value) {
        std::visit(
            [&](const auto integer) {
              WriteDefault(DefaultValue{integer}, bindings, output);
            },
            *argument.value);
      } else {
        WriteType(argument, bindings, output);
      }
    }

    output << '>';
  }
}

void WriteEnum(
    const DeclaredType& type, const CppBindings& bindings,
    std::ostream& output) {
  const auto& definition{*type.enumeration};
  const auto& storage{bindings.types.at(definition.underlying)};

  const auto name{
      definition.is_flags ? GenerateFlagBitsName(type.name) : type.name};

  const auto prefix{definition.is_flags ? "k" + name : name + "::"};

  if (definition.is_flags) {
    output << "using " << type.name << " = " << storage << ";\n\n"
           << "enum " << name << " : " << type.name << " {\n";
  } else {
    output << "enum class " << name << " : " << storage << " {\n";
  }

  for (const auto& member : definition.members) {
    if (definition.is_flags) {
      output << "  " << prefix << member.name << " = 0x" << std::hex
             << std::get<std::uint64_t>(member.value) << std::dec;
    } else {
      output << "  " << member.name << " = ";

      std::visit(
          [&](auto number) {
            WriteDefault(DefaultValue{number}, bindings, output);
          },
          member.value);
    }
    output << ",\n";
  }

  output << "};\n\n";
  output << "[[nodiscard]] constexpr const char* GetPrismEnumName(" << name
         << " value) noexcept {\n"
         << "  switch (value) {\n";

  for (const auto& member : definition.members) {
    if (!member.is_reserved) {
      output << "    case " << prefix << member.name << ": return \""
             << member.GetAuthoredName() << "\";\n";
    }
  }

  output << "    default: return nullptr;\n  }\n}\n\n"
         << "[[nodiscard]] constexpr bool ValidatePrism(" << name
         << " value) noexcept {\n";

  if (definition.is_flags) {
    output << "  const auto bits{static_cast<"
           << bindings.types.at(definition.underlying) << ">(value)};\n"
           << "  return ";

    if (!definition.AcceptsValue(std::uint64_t{0})) output << "bits != 0 && ";

    output << "(bits & ~" << definition.AllowedBits() << "ULL) == 0;\n";
  } else {
    output << "  return GetPrismEnumName(value) != nullptr;\n";
  }

  output << "}\n\n"
         << "[[nodiscard]] constexpr bool TryParsePrism"
         << (definition.is_flags ? "Flag" : "Enum")
         << "(::std::string_view text, " << name << "& value) noexcept {\n";

  for (const auto& member : definition.members) {
    if (!member.is_reserved) {
      output << "  if (text == \"" << member.GetAuthoredName()
             << "\") { value = " << prefix << member.name
             << "; return true; }\n";
    }
  }

  output << "  return false;\n}\n\n";
}

void WriteProperty(
    const Property& property, const CppBindings& bindings,
    std::ostream& output) {
  output << "  ";
  WriteType(property.type, bindings, output);
  output << ' ' << property.name << '{';
  WriteDefault(property.default_value, bindings, output);
  output << "};\n";
}

void WriteStructure(
    const Structure& structure, const CppBindings& bindings,
    std::ostream& output) {
  output << "struct " << structure.name << " {\n";

  for (const auto& property : structure.properties) {
    WriteProperty(property, bindings, output);
  }

  output << "};\n";
}
}  // namespace

void WriteStructures(
    const SemanticModel& model, const CppBindings& bindings,
    std::ostream& output) {
  for (const auto& type : model.enums) {
    WriteEnum(type, bindings, output);
  }

  bool first{true};

  for (const auto& structure : model.structures) {
    if (!first) output << '\n';
    WriteStructure(structure, bindings, output);
    first = false;
  }
}

namespace {
void CollectTypeHeaders(
    const TypeReference& type, const CppBindings& bindings,
    std::set<std::string>& headers) {
  const auto* declared{std::get_if<DeclaredType>(&type.definition)};
  if (!declared) return;

  if (declared->is_external) {
    headers.insert(bindings.native_types.at(QualifiedName(*declared)).include);
  } else if (!declared->header_path.empty()) {
    headers.insert(declared->header_path);
  }

  for (const auto& argument : type.arguments) {
    CollectTypeHeaders(argument, bindings, headers);
  }
}

void CollectPropertyHeaders(
    const Property& property, const CppBindings& bindings,
    std::set<std::string>& headers) {
  CollectTypeHeaders(property.type, bindings, headers);

  if (const auto* constant{
          std::get_if<DeclaredConstant>(&property.default_value)}) {
    headers.insert(
        bindings.native_constants.at(QualifiedName(*constant)).include);
  }
}

std::string GenerateCppName(
    const SemanticModel& model, const Structure& structure) {
  std::string name{"::"};

  for (const auto& segment : model.namespace_segments) {
    name += segment;
    name += "::";
  }

  name += structure.name;
  return name;
}

void WriteMetadata(const Metadata& metadata, std::ostream& output) {
  for (const auto& [key, value] : metadata.entries) {
    output << "    if (key == ";
    WriteString(output, key);
    output << ") return ";
    WriteString(output, value);
    output << ";\n";
  }
}

void WriteRecordMetadata(const Structure& structure, std::ostream& output) {
  if (!structure.metadata.entries.empty()) {
    output << "  static constexpr const char* FindMetadata("
              "::std::string_view key) noexcept {\n";
    WriteMetadata(structure.metadata, output);
    output << "    return nullptr;\n  }\n";
  }
}

void WritePropertyMetadata(const Structure& structure, std::ostream& output) {
  bool has_metadata{false};
  for (const auto& property : structure.properties) {
    if (property.metadata.entries.empty()) continue;

    if (!has_metadata) {
      output << "  static constexpr const char* FindPropertyMetadata("
                "::std::string_view property, ::std::string_view key) noexcept "
                "{\n";
    }

    has_metadata = true;
    output << "    if (property == \"" << property.name << "\") {\n";
    WriteMetadata(property.metadata, output);
    output << "    }\n";
  }

  if (has_metadata) output << "    return nullptr;\n  }\n";
}

void WriteAuthoringOptions(
    const PropertyAuthoring& input, std::ostream& output) {
  if (input.alias.empty() && !input.is_required) return;

  output << ", {";
  if (!input.alias.empty()) {
    output << ".alias = \"" << input.alias << "\"";
  }

  if (input.is_required) {
    if (!input.alias.empty()) output << ", ";
    output << ".is_required = true";
  }

  output << '}';
}

void WriteReflectedProperties(
    const Structure& structure, std::string_view name, std::ostream& output) {
  output << "  static constexpr auto GetProperties() {\n"
         << "    return GenerateProperties(";

  for (std::size_t i{0}; i < structure.properties.size(); ++i) {
    const auto& property{structure.properties[i]};
    if (i != 0) output << ',';

    output << "\n        ";
    const auto* declared{std::get_if<DeclaredType>(&property.type.definition)};

    if (declared && declared->enumeration && declared->enumeration->is_flags) {
      output << "GenerateFlagProperty<"
             << GenerateQualifiedFlagBitsName(*declared) << ">";
    } else {
      output << "GenerateProperty";
    }

    output << "(\"" << property.name << "\", &" << name
           << "::" << property.name;

    WriteAuthoringOptions(property.authoring, output);
    output << ')';
  }

  output << ");\n  }\n";
}

void WriteReflectionTraits(
    const SemanticModel& model, const Structure& structure,
    std::string_view name, std::ostream& output) {
  output << "template <>\nstruct ReflectionTraits<" << name
         << "> {\n  static constexpr char kPrismName[]{\"";

  for (const auto& segment : model.namespace_segments) {
    output << segment << '.';
  }

  output << structure.name << "\"};\n";
  WriteRecordMetadata(structure, output);
  WritePropertyMetadata(structure, output);
  WriteReflectedProperties(structure, name, output);
  output << "};\n";
}
}  // namespace

void WriteDependencyIncludes(
    const SemanticModel& model, const CppBindings& bindings,
    std::ostream& output) {
  bool needs_string_view{!model.enums.empty()};
  std::set<std::string> headers{};

  for (const auto& structure : model.structures) {
    if (!structure.metadata.entries.empty()) needs_string_view = true;

    for (const auto& property : structure.properties) {
      if (!property.metadata.entries.empty()) needs_string_view = true;
      CollectPropertyHeaders(property, bindings, headers);
    }
  }

  if (needs_string_view) output << "#include <string_view>\n\n";

  for (const auto& header : headers) {
    output << "#include \"" << header << "\"\n";
  }

  if (!headers.empty()) output << '\n';
}

void WriteReflection(const SemanticModel& model, std::ostream& output) {
  if (model.structures.empty()) return;

  output << "\nnamespace comet {\nnamespace reflection {\n";

  bool first{true};

  for (const auto& structure : model.structures) {
    if (!first) output << '\n';

    WriteReflectionTraits(
        model, structure, GenerateCppName(model, structure), output);
    first = false;
  }

  output << "}  // namespace reflection\n}  // namespace comet\n";
}

void WriteFooter(std::string_view guard, std::ostream& output) {
  output << "\n#endif  // " << guard << '\n';
}
}  // namespace cpp_detail
}  // namespace prism
