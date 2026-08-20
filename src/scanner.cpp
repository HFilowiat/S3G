// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "scanner.hpp"
#include <expected>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace {
///@brief Maximum directory depth scanned, a safety cap so the iterator
/// won't wander through /, ~ or other deep trees.
constexpr int maxDepth = 5;
} // namespace

/// @brief Recursively collects every .html file in a given root directory
/// @param templatesDirectory Directory to scan
/// @return Full paths of all .html files found, or the reason for failure
std::expected<std::vector<std::filesystem::path>, std::string>
findHtmlFiles(const std::filesystem::path &templatesDirectory) {
  std::vector<std::filesystem::path> htmlFiles;

  std::error_code ec;

  const std::filesystem::directory_options options =
      std::filesystem::directory_options::skip_permission_denied;

  std::filesystem::recursive_directory_iterator directoryIterator(
      templatesDirectory, options, ec);

  if (ec) {
    return std::unexpected("can't scan " + templatesDirectory.string() + ": " +
                           ec.message());
  }

  const std::filesystem::recursive_directory_iterator end;

  for (; directoryIterator != end; ++directoryIterator) {
    if (directoryIterator.depth() >= maxDepth) {
      directoryIterator.disable_recursion_pending();
    }
    const std::filesystem::directory_entry &entry = *directoryIterator;
    std::error_code fileEc;
    if (entry.is_regular_file(fileEc) && !fileEc &&
        entry.path().extension() == ".html") {
      htmlFiles.push_back(entry.path());
    }
  }

  return htmlFiles;
}
