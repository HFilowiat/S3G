// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "core/build_error.hpp"
#include "config/site.hpp"
#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace s3g {

class SiteGraph;

/// @brief Returns whether a string contains an XML 1.0 control character that
/// cannot be represented even after escaping. Tab, newline and carriage return
/// are allowed.
/// @param text Text to inspect.
/// @return true when an invalid control character is present.
bool hasInvalidXmlControl(std::string_view text);

/// @brief Escapes text or an attribute value for XML. Invalid control
/// characters are replaced with U+FFFD so prose-derived values cannot produce
/// malformed XML.
/// @param text Raw text.
/// @return Escaped XML text.
std::string xmlEscape(std::string_view text);

/// @brief Converts an ISO date to the Atom timestamp spelling used by feeds.
/// @param date Validated YYYY-MM-DD date.
/// @return The date at midnight UTC, or the input when it is not a full date.
std::string atomTimestamp(std::string_view date);

/// @brief Generates the deterministic Atom 1.0 document using prepared feed
/// entries.
/// @param site Parsed site config with an enabled feed.
/// @param graph Prepared site graph.
/// @return XML ending in a newline, or the first generation failure.
std::expected<std::string, BuildError>
generateAtomFeed(const SiteConfig &site, const SiteGraph &graph);

/// @brief Generates the deterministic sitemap using prepared page order.
/// @param site Parsed site config with an enabled sitemap.
/// @param graph Prepared site graph.
/// @return XML ending in a newline, or the first generation failure.
std::expected<std::string, BuildError>
generateSitemap(const SiteConfig &site, const SiteGraph &graph);

/// @brief Validates feed and sitemap configuration using prepared indexes.
/// @param site Parsed site config.
/// @param graph Prepared site graph.
/// @return Human-readable configuration errors in deterministic order.
std::vector<std::string>
validateWebOutputs(const SiteConfig &site, const SiteGraph &graph);

} // namespace s3g
