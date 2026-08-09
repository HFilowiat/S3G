// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Fifrok
#include "CLI.hpp"
#include "renderer.hpp"
#include "scanner.hpp"
#include "yaml.hpp"
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <print>
#include <string>
#include <vector>

int main(int argc, char *argv[]) {
  const CliOptions options = parseArgs(argc, argv);

  const std::string templatesPath = options.templates.string();
  const std::string inputPath = options.input.string();

  if (!isPathFound(templatesPath) || !isPathFound(inputPath)) {
    return EXIT_FAILURE;
  }

  const std::vector<std::filesystem::path> htmlTemplates =
      findHtmlFiles(templatesPath);

  if (htmlTemplates.empty()) {
    return EXIT_FAILURE;
  }

  const std::optional<SiteConfig> site = parseConfig(inputPath);
  if (!site) {
    return EXIT_FAILURE;
  }
  std::println("Parsed {} pages", site->pages.size());

  if (!generateSite(*site, htmlTemplates, options.output)) {
    return EXIT_FAILURE;
  }

  if (!copyStatic(options.staticDir, options.output)) {
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
