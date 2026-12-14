// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "config/graph.hpp"
#include "config/site.hpp"
#include "core/build_error.hpp"
#include <expected>
#include <string>
#include <string_view>

namespace s3g {

/// @brief Serializes the site graph as deterministic JSON.
/// @param site Parsed site config.
/// @param graph Prepared graph for the same site.
/// @return JSON ending in a newline.
std::string formatGraphJson(const SiteConfig &site, const SiteGraph &graph);

/// @brief Describes one page's origin, inputs and relationships.
/// @param graph Prepared graph for the site.
/// @param pagePath Page output path, with or without a leading "./".
/// @return The explanation ending in a newline, or an unknown-page error.
std::expected<std::string, BuildError>
formatExplain(const SiteGraph &graph, std::string_view pagePath);

} // namespace s3g
