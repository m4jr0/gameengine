// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SCHEMA_FORMAT_H_
#define PRISM_SCHEMA_FORMAT_H_

namespace prism {
namespace schema {
inline constexpr unsigned kFormatVersion{1};
inline constexpr char kGenerator[]{"prismc/schema"};

// JSON spellings shared by the schema writer and reader.
namespace keys {
// Module.
inline constexpr char kGeneratedBy[]{"generated_by"};
inline constexpr char kFormatVersion[]{"format_version"};
inline constexpr char kNamespace[]{"namespace"};
inline constexpr char kImports[]{"imports"};
inline constexpr char kImportedConstants[]{"imported_constants"};
inline constexpr char kExternalTypes[]{"external_types"};
inline constexpr char kExternalConstants[]{"external_constants"};
inline constexpr char kTypes[]{"types"};

// Declarations and references.
inline constexpr char kName[]{"name"};
inline constexpr char kKind[]{"kind"};
inline constexpr char kType[]{"type"};
inline constexpr char kValue[]{"value"};
inline constexpr char kUnderlying[]{"underlying"};
inline constexpr char kFlags[]{"flags"};
inline constexpr char kMembers[]{"members"};
inline constexpr char kReserved[]{"reserved"};
inline constexpr char kSized[]{"sized"};
inline constexpr char kComponents[]{"components"};
inline constexpr char kNames[]{"names"};
inline constexpr char kParameters[]{"parameters"};
inline constexpr char kConstructors[]{"constructors"};
inline constexpr char kProperties[]{"properties"};
inline constexpr char kArguments[]{"arguments"};

// Property authoring and defaults.
inline constexpr char kAlias[]{"alias"};
inline constexpr char kMetadata[]{"metadata"};
inline constexpr char kRequired[]{"required"};
inline constexpr char kDefault[]{"default"};
inline constexpr char kConstant[]{"constant"};
inline constexpr char kConstructor[]{"constructor"};
inline constexpr char kParameterTypes[]{"parameter_types"};

// Validation.
inline constexpr char kConstraints[]{"constraints"};
inline constexpr char kFinite[]{"finite"};
inline constexpr char kEqual[]{"equal"};
inline constexpr char kNotEqual[]{"not_equal"};
inline constexpr char kMin[]{"min"};
inline constexpr char kMax[]{"max"};
inline constexpr char kExclusiveMin[]{"exclusive_min"};
inline constexpr char kExclusiveMax[]{"exclusive_max"};
inline constexpr char kNonempty[]{"nonempty"};
inline constexpr char kMaxLength[]{"max_length"};
inline constexpr char kMaxLengthBytes[]{"max_length_bytes"};
inline constexpr char kWhen[]{"when"};
inline constexpr char kCondition[]{"condition"};
inline constexpr char kAll[]{"all"};
inline constexpr char kAny[]{"any"};
inline constexpr char kNegated[]{"negated"};
inline constexpr char kRelations[]{"relations"};
inline constexpr char kRule[]{"rule"};
inline constexpr char kProperty[]{"property"};
inline constexpr char kExpected[]{"expected"};
inline constexpr char kEquals[]{"equals"};
inline constexpr char kMessage[]{"message"};
inline constexpr char kKey[]{"key"};
}  // namespace keys

inline constexpr char kEnumKind[]{"enum"};
inline constexpr char kExternalKind[]{"external"};
inline constexpr char kStructKind[]{"struct"};
}  // namespace schema
}  // namespace prism

#endif  // PRISM_SCHEMA_FORMAT_H_
