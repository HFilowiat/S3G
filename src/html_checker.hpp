// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "site.hpp"
#include <string>
#include <vector>

namespace s3g {

/// @brief Parses html and runs accessibility checks against the DOM.
/// @param html Raw html string to parse
/// @param pagePath Path of the page, for error reporting
/// @return List of issues found.
std::vector<DoctorIssue> checkAccessibility(const std::string &html,
                                            const std::string &pagePath);

} // namespace s3g
