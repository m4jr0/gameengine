// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SCHEMA_FORMAT_H_
#define PRISM_SCHEMA_FORMAT_H_

namespace prism {
namespace schema {
inline constexpr unsigned kFirstSupportedVersion{2};
inline constexpr unsigned kRecordMetadataVersion{5};
inline constexpr unsigned kPropertyMetadataVersion{6};
inline constexpr unsigned kFormatVersion{kPropertyMetadataVersion};
inline constexpr char kGenerator[]{"prismc/schema"};
}  // namespace schema
}  // namespace prism

#endif  // PRISM_SCHEMA_FORMAT_H_
