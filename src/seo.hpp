// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "site.hpp"
#include <string>

namespace s3g {
namespace detail {

/// @brief Generates a JSON-LD WebPage structured data snippet for a page.
/// @param page Page to generate structured data for.
/// @param site Site config containing the canonical URL base.
/// @return A JSON-LD string.
std::string generateJsonLd(const Page &page, const SiteConfig &site);

/// @brief Generates OpenGraph meta tags for a page.
/// @param page Page to generate OpenGraph tags for.
/// @return An HTML string with og meta tags.
std::string generateOpenGraph(const Page &page);

} // namespace detail
} // namespace s3g
