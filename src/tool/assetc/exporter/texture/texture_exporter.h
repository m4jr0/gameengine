// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_TEXTURE_TEXTURE_EXPORTER_H_
#define COMET_TOOL_ASSETC_EXPORTER_TEXTURE_TEXTURE_EXPORTER_H_

#include "comet/core/essentials.h"
#include "comet/core/job/job.h"
#include "comet/tool/assetc/asset_exporter.h"

namespace comet {
namespace tool {
namespace assetc {
class TextureExporter : public AssetExporter {
 public:
  static constexpr std::string_view kReferenceKind{"texture"};
  static constexpr CTStringView kExtensions[]{
      COMET_TCHAR("png"), COMET_TCHAR("jpg"), COMET_TCHAR("tga")};

  [[nodiscard]] static constexpr AssetTypes DescribeAssetTypes(CTStringView) {
    return {.source = asset::kTexture};
  }

  TextureExporter() = default;
  TextureExporter(const TextureExporter&) = delete;
  TextureExporter(TextureExporter&&) = delete;
  TextureExporter& operator=(const TextureExporter&) = delete;
  TextureExporter& operator=(TextureExporter&&) = delete;
  ~TextureExporter() override = default;

 protected:
  void PopulateFiles(ResourceFilesContext& context) const override;

 private:
  struct TextureContext {
    s32 tex_width{0};
    s32 tex_height{0};
    s32 tex_channels{0};
    u8* pixel_data{nullptr};
    const schar* path{nullptr};
  };

  static void OnTextureLoading(job::IOJobParamsHandle params_handle);
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_TEXTURE_TEXTURE_EXPORTER_H_
