// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_PRISM_PRISM_REFERENCES_H_
#define COMET_TOOL_ASSETC_EXPORTER_PRISM_PRISM_REFERENCES_H_

// External. ///////////////////////////////////////////////////////////////////
#include <functional>
#include <set>
#include <string>

#include "nlohmann/json_fwd.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/string/tstring.h"
#include "prism/schema/registry.h"

namespace comet {
namespace tool {
namespace assetc {
inline constexpr schar kAssetReferenceKey[]{"asset.ref"};
using EntityReferenceVisitor = std::function<bool(nlohmann::json&)>;

// One dependency set per source, shared by built-in and game records.
class AssetReferences {
 public:
  AssetReferences(const TString& root, nlohmann::json& metadata);
  [[nodiscard]] bool Track(
      const nlohmann::json& path, const schar* kind, std::string& error);

 private:
  const TString& root_;
  std::set<std::string> models_{};
  nlohmann::json& inputs_;
};

[[nodiscard]] bool ValidateReferenceMetadata(
    const prism::schema::Registry& registry, std::string& error);

// Walk only authored fields. An empty visitor leaves entity IDs untouched.
[[nodiscard]] bool VisitPrismReferences(
    const prism::schema::Type& type, nlohmann::json& source,
    AssetReferences* assets, const EntityReferenceVisitor& visit_entity,
    std::string& error);
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_PRISM_PRISM_REFERENCES_H_
