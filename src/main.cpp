// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "CLI.hpp"
#include "checker.hpp"
#include "renderer.hpp"
#include "scanner.hpp"
#include "static.hpp"
#include "yaml.hpp"
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <print>
#include <string>
#include <vector>

int main(int argc, char *argv[]) {
  const std::expected<CliOptions, int> parsedArgs = parseArgs(argc, argv);
  bool checkPassed = true; // flag for --check
  if (!parsedArgs) {
    return parsedArgs.error();
  }
  const CliOptions &options = *parsedArgs;

  const std::string templatesPath = options.templates.string();
  const std::string inputPath = options.input.string();

  std::println("Checking for {}...", templatesPath);
  if (!pathExists(templatesPath)) {
    std::println("{} not found", templatesPath);
    return EXIT_FAILURE;
  }
  std::println("{} found", templatesPath);

  std::println("Checking for {}...", inputPath);
  if (!pathExists(inputPath)) {
    std::println("{} not found", inputPath);
    return EXIT_FAILURE;
  }
  std::println("{} found", inputPath);

  const std::expected<std::vector<std::filesystem::path>, std::string>
      htmlTemplates = findHtmlFiles(templatesPath);
  if (!htmlTemplates) {
    std::println(stderr, "Failed to scan {}: {}", templatesPath,
                 htmlTemplates.error());
    return EXIT_FAILURE;
  }

  std::println("Found {} .html files", htmlTemplates->size());

  if (htmlTemplates->empty()) {
    return EXIT_FAILURE;
  }

  const std::expected<SiteConfig, std::string> site = parseConfig(inputPath);
  if (!site) {
    std::println(stderr, "Failed to parse config {}: {}", inputPath,
                 site.error());
    return EXIT_FAILURE;
  }
  std::println("Parsed {} pages", site->pages.size());

  const std::expected<void, std::string> generated = generateSite(
      *site, *htmlTemplates, options.output, options.proseDir, options.check);
  if (!generated) {
    std::println(stderr, "Failed to generate site: {}", generated.error());
    return EXIT_FAILURE;
  }

  const std::vector<LinkCheckResult> brokenLinks = checkInternalLinks(*site);
  if (!brokenLinks.empty()) {
    for (const LinkCheckResult &link : brokenLinks) {
      std::println(stderr, "Broken link in {}: {}", link.sourcePage,
                   link.linkTarget);
    }
    if (options.check) {
      checkPassed = false;
    }
    std::println(stderr, "WARNING: {} broken link(s) found",
                 brokenLinks.size());
  }

  // NOTE: Not sure what the right behaviour for this is. On one hand metadata
  // isn't required, on the other validation passing when there's warnings is
  // kinda weird. Maybe adding a `--strict` option has merit?
  const std::vector<MetadataWarning> metadataWarnings = checkMetadata(*site);
  if (!metadataWarnings.empty()) {
    for (const MetadataWarning &warn : metadataWarnings) {
      std::println(stderr, "Metadata warning in {}: {}", warn.page,
                   warn.message);
    }
    std::println(stderr, "WARNING: {} metadata warning(s) found",
                 metadataWarnings.size());
  }

  if (!checkPassed) {
    return EXIT_FAILURE;
  }
  if (options.check) {
    std::println("Validation passed");
    return EXIT_SUCCESS;
  }
  std::println("Rendered {} pages", site->pages.size());

  const std::expected<void, std::string> copied =
      copyStatic(options.staticDir, options.output);
  if (!copied) {
    std::println(stderr, "Failed to copy static files: {}", copied.error());
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
