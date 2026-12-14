// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "core/build_error.hpp"
#include "output/manifest.hpp"
#include "render/renderer.hpp"
#include "config/site.hpp"
#include <expected>
#include <string>
#include <vector>

namespace s3g {

/// @brief Outputs produced by one generate run, after collision validation.
struct OutputPlan {
  Manifest manifest;
  std::vector<std::string> staticPaths; ///< Normalized static output paths.
};

/// @brief Validates generated output paths and combines them with static
/// assets into the manifest for this build.
/// @param site Parsed site config.
/// @param rendered Rendered pages awaiting write-out.
/// @param staticPaths Site-relative static paths from listStaticFiles.
/// @return The validated plan, or the first collision or unsafe path.
std::expected<OutputPlan, BuildError>
planOutputs(const SiteConfig &site, const RenderResult &rendered,
            const std::vector<std::string> &staticPaths);

} // namespace s3g
