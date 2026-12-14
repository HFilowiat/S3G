// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "core/build_error.hpp"
#include "config/graph.hpp"
#include "config/site.hpp"
#include <expected>
#include <memory>
#include <string_view>

namespace s3g {

/// @brief Fully expanded site plus the graph built from it.
///
/// The site is heap-allocated so the graph's pointers stay valid when this
/// value is moved.
struct ParsedSite {
  std::unique_ptr<SiteConfig> site;
  SiteGraph graph;
};

/// @brief Reads, validates and expands a YAML site config.
/// @param path Path to the YAML file.
/// @param includeDrafts Whether collection entries marked draft are published.
/// @return The fully expanded SiteConfig, or the failure reason.
std::expected<SiteConfig, BuildError> parseConfig(std::string_view path,
                                                  bool includeDrafts = false);

/// @brief Reads, validates, expands and indexes a YAML site config.
/// @param path Path to the YAML file.
/// @param includeDrafts Whether collection entries marked draft are published.
/// @return The expanded site and its graph, or the failure reason.
std::expected<ParsedSite, BuildError>
parseConfigWithGraph(std::string_view path, bool includeDrafts = false);

} // namespace s3g
