// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "core/build_error.hpp"
#include "config/graph.hpp"
#include "config/site.hpp"
#include "render/template.hpp"
#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace s3g {

namespace prose {
class Cache;
}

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

/// @brief One render pass: rendered pages plus the per-page resolution log.
struct RenderResult {
  std::vector<RenderedPage> pages; ///< In SiteConfig order.
  std::vector<std::vector<tpl::ResolutionEvent>>
      events; ///< Parallel to pages; one event per tag lookup.
};

/// @brief Frame tree for one render pass: one frame per page.
struct SiteFrames {
  std::vector<tpl::Frame> pages; ///< Parallel to SiteConfig::pages order.
};

/// @brief Reads and compiles snippet templates keyed by filename stem,
/// keeping raw sources for diagnostics and soundness checking.
/// @param htmlTemplates Full paths to the .html snippet templates.
/// @return The snippet set, or the failure reason.
std::expected<SnippetSet, BuildError>
loadSnippets(const std::vector<std::filesystem::path> &htmlTemplates);

/// @brief Callback invoked for each rendered page before storage.
using RenderedPageVisitor = std::function<void(const RenderedPage &)>;

/// @brief Validates page paths and renders every page in memory using a
/// pre-built frame tree, recording each tag lookup for auditing.
/// @param site Parsed site config.
/// @param snippets Snippet set compiled by loadSnippets.
/// @param frames Frame tree built by buildSiteFrames.
/// @param keepHtml Whether to retain rendered page bodies in the result.
/// @param visitor Called with each page before storage. When keepHtml is false,
///        the page is still visited and then discarded.
/// @return Pages in SiteConfig order plus their resolution events, or the
/// failure reason.
std::expected<RenderResult, BuildError>
renderSite(const SiteConfig &site, const SnippetSet &snippets,
           const SiteFrames &frames, bool keepHtml = true,
           const RenderedPageVisitor &visitor = {});

/// @brief Atomically writes already-rendered pages into outputDirectory,
/// creating parent directories. Failed writes leave no partial page.
/// @param pages Rendered pages from renderSite.
/// @param outputDirectory Destination directory.
/// @return void on success, or the failure reason.
std::expected<void, BuildError>
writeRenderedPages(const std::vector<RenderedPage> &pages,
                   const std::filesystem::path &outputDirectory);

/// @brief Builds per-page frames without rendering or writing.
/// @param site Parsed site config.
/// @param proseDirectory Directory prose files are resolved against.
/// @return Frames on success, or the failure reason.
std::expected<SiteFrames, BuildError>
buildSiteFrames(const SiteConfig &site,
                const std::filesystem::path &proseDirectory);

/// @brief Builds per-page frames using a prepared site graph.
/// @param site Parsed site config.
/// @param proseDirectory Directory prose files are resolved against.
/// @param graph Prepared structural view of the same site.
/// @return Frames on success, or the failure reason.
std::expected<SiteFrames, BuildError>
buildSiteFrames(const SiteConfig &site,
                const std::filesystem::path &proseDirectory,
                const SiteGraph &graph);

/// @brief Builds frames while skipping data the page's snippets cannot use.
/// @param site Parsed site config.
/// @param proseDirectory Directory prose files are resolved against.
/// @param graph Prepared structural view of the same site.
/// @param proseCache Cache reused by later link checks.
/// @param snippets Compiled snippets used for usage analysis.
/// @return Frames on success, or the failure reason.
std::expected<SiteFrames, BuildError>
buildSiteFrames(const SiteConfig &site,
                const std::filesystem::path &proseDirectory,
                const SiteGraph &graph, prose::Cache &proseCache,
                const SnippetSet &snippets);

} // namespace s3g
