// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Fifrok
#include "scanner.hpp"
#include <filesystem>
#include <print>

namespace {
///@brief Maximum directory depth scanned, a safety cap so the iterator
/// won't wander through /, ~ or other deep trees.
constexpr int maxDepth = 5;
} // namespace

/// @brief Recusively collets every .html file in a given root directory.
/// @param templatesDirectory Directory to scan
/// @return Full paths of all .html files found.
std::vector<std::filesystem::path>
findHtmlFiles(const std::filesystem::path &templatesDirectory) {
  std::vector<std::filesystem::path> htmlFiles;

  const std::filesystem::directory_options options =
      std::filesystem::directory_options::skip_permission_denied;

  std::filesystem::recursive_directory_iterator directoryIterator(
      templatesDirectory, options);
  const std::filesystem::recursive_directory_iterator end;

  for (; directoryIterator != end; ++directoryIterator) {
    if (directoryIterator.depth() >= maxDepth) {
      directoryIterator.disable_recursion_pending();
    }
    const std::filesystem::directory_entry &entry = *directoryIterator;
    if (entry.is_regular_file() && entry.path().extension() == ".html") {
      htmlFiles.push_back(entry.path());
    }
  }

  std::println(stdout, "Found {} .html files", htmlFiles.size());
  return htmlFiles;
}
