// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include <string>

/// @brief Escapes a string for safe embedding in HTML text content.
/// @param in Raw string.
/// @param out Append destination.
void escapeHtml(const std::string &in, std::string &out);

/// @brief Escapes a string for safe embedding in HTML attribute values.
/// @param in Raw string.
/// @param out Append destination.
void escapeHtmlAttr(const std::string &in, std::string &out);

/// @brief Escapes a string for safe embedding in JSON string values.
/// @param input Raw string.
/// @return The escaped string.
std::string jsonEscape(const std::string &input);

/// @brief Escapes a string for safe embedding in HTML attribute values.
/// @param input Raw string.
/// @return The escaped string.
std::string htmlAttrEscape(const std::string &input);
