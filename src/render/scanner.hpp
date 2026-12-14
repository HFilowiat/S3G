// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "core/build_error.hpp"
#include <expected>
#include <filesystem>
#include <vector>

namespace s3g {

/// @brief Maximum directory depth scanned, a safety cap so the iterator
/// won't wander through /, ~ or other deep trees. Deeper directories are
/// reported via ScanResult::truncatedDirectories.
inline constexpr int kMaxScanDepth = 5;

/// @brief Outcome of scanning the templates directory.
struct ScanResult {
  std::vector<std::filesystem::path> htmlFiles;
  std::vector<std::filesystem::path> truncatedDirectories;
};

/// @brief Recursively collects every .html file in a given root directory
/// @param templatesDirectory Directory to scan
/// @return Found .html files plus directories skipped at the depth cap, or
/// the reason for failure
std::expected<ScanResult, BuildError>
findHtmlFiles(const std::filesystem::path &templatesDirectory);

} // namespace s3g
