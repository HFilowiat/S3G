// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "core/build_error.hpp"
#include "config/graph.hpp"
#include "render/renderer.hpp"
#include "config/site.hpp"
#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace s3g {

namespace prose {
class Cache;
}

std::vector<s3g::MetadataWarning> checkMetadata(const s3g::SiteConfig &site);

/// @brief Checks nav, element-value and prose links against generated outputs.
/// Nav links resolve against the site root; element values and prose links
/// resolve against the containing page's directory, matching how a browser
/// resolves them against the published page URL.
/// @param site Parsed site config.
/// @param proseDirectory Directory `from` paths are resolved against.
/// @param pagePaths Known generated output paths in normalized form.
/// @return Broken links with raw targets and their source pages.
std::vector<LinkCheckResult>
checkInternalLinks(const s3g::SiteConfig &site,
                   const std::filesystem::path &proseDirectory,
                   const std::set<std::string> &pagePaths);

/// @brief Checks links using a shared prose parse cache.
/// @param site Parsed site config.
/// @param proseDirectory Directory `from` paths are resolved against.
/// @param pagePaths Known generated output paths in normalized form.
/// @param proseCache Cache reused by frame building and link checks.
/// @return Broken links with raw targets and their source pages.
std::vector<LinkCheckResult>
checkInternalLinks(const s3g::SiteConfig &site,
                   const std::filesystem::path &proseDirectory,
                   const std::set<std::string> &pagePaths,
                   prose::Cache &proseCache);

/// @brief Cross-references names snippets read against the site.
///
/// Missing references are read from the renderer's own resolution log recorded
/// during the render this call performs, so findings carry snippet line:column
/// plus the page where the reference fails. Unused provided values stay a
/// site-wide pass because a value can satisfy an ancestor scope.
/// @param site Parsed site config.
/// @param snippets Snippet set compiled by loadSnippets.
/// @param proseDirectory Directory `from` paths are resolved against.
/// @return Missing-reference findings first, in render order and with
///         coordinates, then unused-value findings alphabetically, or the
///         failure reason when the frame tree cannot be built or the render
///         fails.
std::expected<std::vector<s3g::SoundnessWarning>, s3g::BuildError>
checkTemplateSoundness(const s3g::SiteConfig &site,
                       const s3g::SnippetSet &snippets,
                       const std::filesystem::path &proseDirectory);

/// @brief Gathers every config/template finding using a prepared site graph.
///
/// The caller must render the site once (renderSite) and supply the resolution
/// events, so prose is read and tags resolved a single time. Cannot fail;
/// individual checks skip unreadable inputs.
/// @param site Parsed site config.
/// @param snippets Snippet set compiled by loadSnippets.
/// @param proseDirectory Directory prose files are resolved against.
/// @param events Per-page resolution log recorded by renderSite.
/// @param graph Prepared structural view of the same site.
/// @return The combined findings.
s3g::AuditReport
runAudit(const s3g::SiteConfig &site, const s3g::SnippetSet &snippets,
         const std::filesystem::path &proseDirectory,
         const std::vector<std::vector<tpl::ResolutionEvent>> &events,
         const s3g::SiteGraph &graph);

/// @brief Prepared context for validating links in rendered HTML.
struct RenderedLinkContext {
  std::set<std::string> outputPaths; ///< Generated and copied output paths.
  std::set<std::string> navTargets;  ///< Resolved nav targets checked earlier.
};

/// @brief Builds the rendered-link validation context.
/// @param site Parsed site config.
/// @param graph Prepared structural view.
/// @param staticPaths Copied static output paths.
/// @return Prepared path and nav target sets.
RenderedLinkContext makeRenderedLinkContext(
    const SiteConfig &site, const SiteGraph &graph,
    const std::vector<std::string> &staticPaths);

/// @brief Checks links and assets found in one rendered page.
/// @param page Rendered page.
/// @param context Prepared validation context.
/// @param broken Findings appended here.
void checkRenderedPageLinks(const RenderedPage &page,
                            const RenderedLinkContext &context,
                            std::vector<LinkCheckResult> &broken);

/// @brief Gathers findings while reusing a prose parse cache.
/// @param site Parsed site config.
/// @param snippets Snippet set compiled by loadSnippets.
/// @param proseDirectory Directory prose files are resolved against.
/// @param events Per-page resolution log recorded by renderSite.
/// @param graph Prepared structural view of the same site.
/// @param proseCache Cache reused from frame building.
/// @param staticPaths Copied static output paths.
/// @param renderedLinks Findings already collected from rendered pages.
/// @param staticDirectory Static source directory used to validate CSS.
/// @return The combined findings.
s3g::AuditReport
runAudit(const s3g::SiteConfig &site, const s3g::SnippetSet &snippets,
         const std::filesystem::path &proseDirectory,
         const std::vector<std::vector<tpl::ResolutionEvent>> &events,
         const s3g::SiteGraph &graph, prose::Cache &proseCache,
         const std::vector<std::string> &staticPaths = {},
         const std::vector<s3g::LinkCheckResult> &renderedLinks = {},
         const std::filesystem::path &staticDirectory = {});

/// @brief Runs a full site audit using a prepared site graph.
/// @param site Parsed site config.
/// @param snippets Snippet set compiled by loadSnippets.
/// @param proseDirectory Directory that contains prose files.
/// @param graph Prepared structural view of the same site.
/// @param staticPaths Copied static output paths.
/// @param staticDirectory Static source directory used to validate CSS.
/// @return The combined audit findings, or the failure reason.
std::expected<s3g::AuditReport, s3g::BuildError>
runDoctor(const s3g::SiteConfig &site, const s3g::SnippetSet &snippets,
          const std::filesystem::path &proseDirectory,
          const s3g::SiteGraph &graph,
          const std::vector<std::string> &staticPaths = {},
          const std::filesystem::path &staticDirectory = {});

} // namespace s3g
