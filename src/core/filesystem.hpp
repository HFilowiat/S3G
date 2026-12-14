// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "core/build_error.hpp"
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

namespace s3g {

/// @brief Normalizes a path for duplicate and collision comparisons.
/// @param path Path as written in the config.
/// @return Lexically normal, forward-slash form.
std::string comparisonPath(std::string_view path);

/// @brief Validates a relative, non-empty path with no parent traversal.
/// @param path Path to validate.
/// @param fieldName Name used in the failure message.
/// @return void on success, or the failure reason.
std::expected<void, BuildError>
validateRelativePath(std::string_view path, std::string_view fieldName);

/// @brief Validates a relative output path ending in .html or .htm.
/// @param path Path to validate.
/// @param fieldName Name used in the failure message.
/// @return void on success, or the failure reason.
std::expected<void, BuildError>
validateOutputPath(std::string_view path, std::string_view fieldName);

/// @brief Validates a relative output path ending in .xml.
/// @param path Path to validate.
/// @param fieldName Name used in the failure message.
/// @return void on success, or the failure reason.
std::expected<void, BuildError>
validateXmlOutputPath(std::string_view path, std::string_view fieldName);

/// @brief Checks whether a path exists.
/// @param pathToCheck Path to query.
/// @return Whether the path exists, or why it could not be queried.
std::expected<bool, BuildError> pathExists(std::string_view pathToCheck);

/// @brief Atomically writes one file, creating parent directories. Content
/// lands in a sibling temporary file that is renamed into place, so an
/// interrupted write never leaves a truncated destination.
/// @param path Destination path.
/// @param content File contents.
/// @return void on success, or the failure reason.
std::expected<void, BuildError>
writeFileAtomic(const std::filesystem::path &path, std::string_view content);

} // namespace s3g
