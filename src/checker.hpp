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

/// @brief Cross-references names snippets read using the name every
/// rendered frame's scope provides. Missing references are resolved
/// against the exact scope chain (same rules as the renderer), so findings
/// carry snippet line:column plus the page where the reference
/// fails; unused provided values stay a site-wide pass (a value can satisfy
/// an ancestor scope). Falls back to a scope-insensitive heuristic when the
/// frame tree cannot be built.
/// @param site Parsed site config.
/// @param snippets Snippet set compiled by loadSnippets.
/// @param proseDirectory Directory `from` paths are resolved against.
/// @return Missing-reference findings first (with coordinates), then
///         unused-value findings, both alphabetically.
std::vector<s3g::SoundnessWarning>
checkTemplateSoundness(const s3g::SiteConfig &site,
                       const s3g::SnippetSet &snippets,
                       const std::filesystem::path &proseDirectory);

/// @brief Gathers every config/template finding in one pass: broken links,
/// metadata warnings and template soundness. Cannot fail, individual checks
/// skip unreadable inputs. When frames is null the soundness pass builds the
/// frame tree itself (reading prose once).
/// @param site Parsed site config.
/// @param snippets Snippet set compiled by loadSnippets.
/// @param proseDirectory Directory prose files are resolved against.
/// @param frames Pre-built frame tree to reuse, or nullptr to build it.
/// @return The combined findings.
s3g::AuditReport runAudit(const s3g::SiteConfig &site,
                          const s3g::SnippetSet &snippets,
                          const std::filesystem::path &proseDirectory,
                          const s3g::SiteFrames *frames = nullptr);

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
