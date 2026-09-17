// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "build_error.hpp"
#include "renderer.hpp"
#include "site.hpp"
#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace s3g {

/// @brief Collects every page path in normalized comparison form.
/// @param site Parsed site config.
/// @return Page paths, deduplicated.
std::set<std::string> buildPagePaths(const s3g::SiteConfig &site);

std::vector<s3g::MetadataWarning> checkMetadata(const s3g::SiteConfig &site);

/// @brief Checks nav, element-value and prose links against generated pages.
/// Nav links resolve against the site root; element values and prose links
/// resolve against the containing page's directory, matching how a browser
/// resolves them against the published page URL.
/// @param site Parsed site config.
/// @param proseDirectory Directory `from` paths are resolved against.
/// @param pagePaths All generated page paths in normalized form
/// (buildPagePaths).
/// @return Broken links with raw targets and their source pages.
std::vector<LinkCheckResult>
checkInternalLinks(const s3g::SiteConfig &site,
                   const std::filesystem::path &proseDirectory,
                   const std::set<std::string> &pagePaths);

/// @brief Cross-references names snippets read against the site. Missing
/// references are read from the renderer's own resolution log recorded during
/// the render this call performs, so findings carry snippet line:column plus
/// the page where the reference fails; unused provided values stay a
/// site-wide pass (a value can satisfy an ancestor scope).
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

/// @brief Gathers every config/template finding in one pass: broken links,
/// metadata warnings and template soundness. The caller must render the site
/// once (renderSite) and supply the resolution events, so prose is read and
/// tags resolved a single time. Cannot fail; individual checks skip unreadable
/// inputs.
/// @param site Parsed site config.
/// @param snippets Snippet set compiled by loadSnippets.
/// @param proseDirectory Directory prose files are resolved against.
/// @param events Per-page resolution log recorded by renderSite.
/// @return The combined findings.
s3g::AuditReport
runAudit(const s3g::SiteConfig &site, const s3g::SnippetSet &snippets,
         const std::filesystem::path &proseDirectory,
         const std::vector<std::vector<tpl::ResolutionEvent>> &events);

/// @brief Runs a full site audit: renders pages in memory, then checks
/// links, metadata, soundness and accessibility.
/// @param site Parsed site config.
/// @param snippets Snippet set compiled by loadSnippets.
/// @param proseDirectory Directory that contains prose files.
/// @return DoctorReport on success, or the failure reason.
std::expected<s3g::DoctorReport, s3g::BuildError>
runDoctor(const s3g::SiteConfig &site, const s3g::SnippetSet &snippets,
          const std::filesystem::path &proseDirectory);

} // namespace s3g
