// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "output/plan.hpp"
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace s3g {

std::expected<OutputPlan, BuildError>
planOutputs(const SiteConfig &site, const RenderResult &rendered,
            const std::vector<std::string> &staticPaths) {
  OutputPlan plan;
  std::set<std::string> protectedPaths;

  const auto addProtected = [&](std::string_view path)
      -> std::expected<void, BuildError> {
    const std::expected<std::string, BuildError> normalized =
        normalizeManifestPath(path);
    if (!normalized) {
      return std::unexpected(normalized.error());
    }
    if (!protectedPaths.insert(*normalized).second) {
      return std::unexpected(BuildError{"output path '" + *normalized +
                                        "' is generated more than once"});
    }
    plan.manifest.outputs.insert(*normalized);
    return {};
  };

  for (const RenderedPage &page : rendered.pages) {
    const std::expected<void, BuildError> added =
        addProtected(page.path.generic_string());
    if (!added) {
      return std::unexpected(added.error());
    }
  }
  if (site.feed) {
    const std::expected<void, BuildError> added = addProtected(site.feed->path);
    if (!added) {
      return std::unexpected(added.error());
    }
  }
  if (site.sitemap) {
    const std::expected<void, BuildError> added =
        addProtected(site.sitemap->path);
    if (!added) {
      return std::unexpected(added.error());
    }
  }

  for (const std::string &path : staticPaths) {
    const std::expected<std::string, BuildError> normalized =
        normalizeManifestPath(path);
    if (!normalized) {
      return std::unexpected(normalized.error());
    }
    if (protectedPaths.contains(*normalized)) {
      return std::unexpected(BuildError{"static file '" + *normalized +
                                        "' collides with a generated output"});
    }
    if (*normalized == manifestFileName) {
      return std::unexpected(BuildError{"static file '" + *normalized +
                                        "' collides with the build manifest"});
    }
    if (!plan.manifest.outputs.insert(*normalized).second) {
      return std::unexpected(BuildError{"static file '" + *normalized +
                                        "' is copied more than once"});
    }
    plan.staticPaths.push_back(*normalized);
  }

  return plan;
}

} // namespace s3g
