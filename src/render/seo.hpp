// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "config/site.hpp"
#include <string>

namespace s3g {
namespace detail {

/// @brief Generates a PageKind-aware JSON-LD structured data snippet.
/// @param page Page to generate structured data for.
/// @param site Site config containing URL, title, image and language.
/// @return A JSON-LD string.
std::string generateJsonLd(const Page &page, const SiteConfig &site);

/// @brief Generates PageKind-aware OpenGraph meta tags for a page.
/// @param page Page to generate OpenGraph tags for.
/// @param site Site config containing URL, title, image and language.
/// @return An HTML string with og meta tags.
std::string generateOpenGraph(const Page &page, const SiteConfig &site);

} // namespace detail
} // namespace s3g
