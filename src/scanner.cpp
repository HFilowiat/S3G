// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "scanner.hpp"
#include <expected>
#include <filesystem>
#include <system_error>
#include <vector>

namespace s3g {

std::expected<ScanResult, BuildError>
findHtmlFiles(const std::filesystem::path &templatesDirectory) {
  ScanResult result;

  std::error_code ec;

  const std::filesystem::directory_options options =
      std::filesystem::directory_options::skip_permission_denied;

  std::filesystem::recursive_directory_iterator directoryIterator(
      templatesDirectory, options, ec);

  if (ec) {
    return std::unexpected(BuildError{
        "can't scan " + templatesDirectory.string() + ": " + ec.message(),
        {},
        0,
        0,
        0});
  }

  const std::filesystem::recursive_directory_iterator end;

  for (; directoryIterator != end; ++directoryIterator) {
    const std::filesystem::directory_entry &entry = *directoryIterator;

    if (directoryIterator.depth() >= kMaxScanDepth) {
      std::error_code dirEc;
      if (entry.is_directory(dirEc) && !dirEc) {
        result.truncatedDirectories.push_back(entry.path());
      }
      directoryIterator.disable_recursion_pending();
    }

    std::error_code fileEc;
    if (entry.is_regular_file(fileEc) && !fileEc &&
        entry.path().extension() == ".html") {
      result.htmlFiles.push_back(entry.path());
    }
  }

  return result;
}

} // namespace s3g
