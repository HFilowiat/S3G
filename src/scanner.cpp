// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Fifrok
#include "scanner.hpp"
#include <print>

// TODO: Would be nice to have a depth limit here as a safty cap, if somebody
// passes /,~ or some other dumbassery here. Should be fine either way.
std::vector<std::filesystem::path>
findHtmlFiles(const std::filesystem::path &templatesDirectory) {
  std::vector<std::filesystem::path> htmlFiles;

  const std::filesystem::directory_options options =
      std::filesystem::directory_options::skip_permission_denied;

  for (const std::filesystem::directory_entry &entry :
       std::filesystem::recursive_directory_iterator(templatesDirectory,
                                                     options)) {
    if (entry.is_regular_file() && entry.path().extension() == ".html") {
      htmlFiles.push_back(entry.path());
    }
  }
  std::println(stdout, "Found {} .html files", htmlFiles.size());
  return htmlFiles;
}
