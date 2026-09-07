// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "build_error.hpp"
#include "site.hpp"
#include "template.hpp"
#include <expected>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace s3g {

/// @brief Compiled snippets plus their raw source text, loaded exactly once
/// per run and shared by rendering, soundness checking and doctor.
struct SnippetSet {
  std::map<std::string, std::vector<tpl::Node>> nodes;
  std::map<std::string, std::string> sources;
};

/// @brief One fully rendered page awaiting write-out or audit.
struct RenderedPage {
  std::filesystem::path path; ///< Page path relative to the output root.
  std::string html;           ///< Rendered page contents.
};

/// @brief Frame tree for one render pass: navbar plus one frame per page.
struct SiteFrames {
  tpl::Frame navbar; ///< Template for the reserved navbar shell slot.
  std::vector<tpl::Frame> pages; ///< Parallel to SiteConfig::pages order.
};

/// @brief Reads and compiles snippet templates keyed by filename stem,
/// keeping raw sources for diagnostics and soundness checking.
/// @param htmlTemplates Full paths to the .html snippet templates.
/// @return The snippet set, or the failure reason.
std::expected<SnippetSet, BuildError>
loadSnippets(const std::vector<std::filesystem::path> &htmlTemplates);

/// @brief Validates page paths and renders every page in memory without
/// touching the file system.
/// @param site Parsed site config.
/// @param snippets Snippet set compiled by loadSnippets.
/// @param proseDirectory Directory prose files are resolved against.
/// @return Pages in SiteConfig order, or the failure reason.
std::expected<std::vector<RenderedPage>, BuildError>
renderSite(const SiteConfig &site, const SnippetSet &snippets,
           const std::filesystem::path &proseDirectory);

/// @brief Renders every page in memory using a pre-built frame tree.
/// @return Pages in SiteConfig order, or the failure reason.
std::expected<std::vector<RenderedPage>, BuildError>
renderSite(const SiteConfig &site, const SnippetSet &snippets,
           const std::filesystem::path &proseDirectory,
           const SiteFrames &frames);

/// @brief Renders the whole site and writes it into outputDirectory.
/// @param site Parsed site config.
/// @param snippets Snippet set compiled by loadSnippets.
/// @param outputDirectory Destination directory for rendered pages.
/// @param proseDirectory Directory prose files are resolved against.
/// @return void on success, or the failure reason.
std::expected<void, BuildError>
generateSite(const SiteConfig &site, const SnippetSet &snippets,
             const std::filesystem::path &outputDirectory,
             const std::filesystem::path &proseDirectory);

/// @brief Renders and writes the whole site using a pre-built frame tree.
/// @param frames Frame tree built by buildSiteFrames.
/// @return void on success, or the failure reason.
std::expected<void, BuildError>
generateSite(const SiteConfig &site, const SnippetSet &snippets,
             const std::filesystem::path &outputDirectory,
             const SiteFrames &frames);

/// @brief Builds navbar and per-page frames without rendering or writing.
/// @param site Parsed site config.
/// @param proseDirectory Directory prose files are resolved against.
/// @return Frames on success, or the failure reason.
std::expected<SiteFrames, BuildError>
buildSiteFrames(const SiteConfig &site,
                const std::filesystem::path &proseDirectory);

/// @brief Serializes frames into a deterministic debug tree.
/// @param site Parsed site config providing page paths.
/// @param frames Frames built by buildSiteFrames.
/// @return Multi-line text ending with a newline.
std::string serializeSiteFrames(const SiteConfig &site,
                                const SiteFrames &frames);

} // namespace s3g
