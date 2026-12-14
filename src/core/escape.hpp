// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include <string>
#include <string_view>

namespace s3g {
namespace detail {

/// @brief Escapes a string for safe embedding in HTML text content or
/// attribute values. &, <, > are mandatory everywhere, and both quote
/// characters are escaped so values cannot break out of single- or
/// double-quoted attributes regardless of which the caller uses.
/// @param in Raw string.
/// @param out Append destination.
void escapeHtml(std::string_view in, std::string &out);

/// @brief Escapes a string for safe embedding in JSON string values.
/// @param input Raw string.
/// @return The escaped string.
std::string jsonEscape(std::string_view input);

/// @brief Returns an escaped copy of a string.
/// @param in Raw string.
/// @return The escaped string.
std::string escapeHtml(std::string_view in);

} // namespace detail
} // namespace s3g
