// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include <string>

namespace s3g {
namespace detail {

/// @brief Escapes a string for safe embedding in HTML text content or
/// attribute values. &, <, > are mandatory everywhere, and
/// both quote characters are escaped so values cannot break out of single-
/// or double-quoted attributes regardless of which the caller uses.
/// @param in Raw string.
/// @param out Append destination.
void escapeHtml(const std::string &in, std::string &out);

/// @brief Overload that returns instead of doing the escaping in-place.
/// @param in Raw string.
/// @return The escaped string.
std::string escapeHtml(const std::string &in);

/// @brief Escapes a string for safe embedding in JSON string values.
/// @param input Raw string.
/// @return The escaped string.
std::string jsonEscape(const std::string &input);

} // namespace detail
} // namespace s3g
