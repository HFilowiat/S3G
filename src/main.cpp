// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "cli.hpp"
#include "checker.hpp"
#include "renderer.hpp"
#include "scanner.hpp"
#include "static.hpp"
#include "yaml.hpp"
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <print>
#include <set>
#include <string>
#include <vector>

int main(int argc, char *argv[]) {
  const std::expected<CliOptions, int> parsedArgs = parseArgs(argc, argv);
  bool checkPassed = true;
  if (!parsedArgs) {
    return parsedArgs.error();
  }
  const CliOptions &options = *parsedArgs;

  const std::string templatesPath = options.templates.string();
  const std::string inputPath = options.input.string();

  if (!options.quiet) {
    std::println("checking for {}...", templatesPath);
  }
  if (!pathExists(templatesPath)) {
    if (!options.quiet) {
      std::println("{} not found", templatesPath);
    }
    return EXIT_FAILURE;
  }
  if (!options.quiet) {
    std::println("{} found", templatesPath);
  }

  if (!options.quiet) {
    std::println("checking for {}...", inputPath);
  }
  if (!pathExists(inputPath)) {
    if (!options.quiet) {
      std::println("{} not found", inputPath);
    }
    return EXIT_FAILURE;
  }
  if (!options.quiet) {
    std::println("{} found", inputPath);
  }

  const std::expected<std::vector<std::filesystem::path>, std::string>
      htmlTemplates = findHtmlFiles(templatesPath);
  if (!htmlTemplates) {
    std::println(stderr, "failed to scan {}: {}", templatesPath,
                 htmlTemplates.error());
    return EXIT_FAILURE;
  }

  if (!options.quiet) {
    std::println("found {} .html files", htmlTemplates->size());
  }

  if (htmlTemplates->empty()) {
    std::println(stderr, "no HTML templates found in {}", templatesPath);
    return EXIT_FAILURE;
  }

  const std::expected<SiteConfig, std::string> site = parseConfig(inputPath);
  if (!site) {
    // failed to parse config
    std::println(stderr, "{}: {}", inputPath, site.error());
    return EXIT_FAILURE;
  }
  if (!options.quiet) {
    std::println("parsed {} pages", site->pages.size());
  }

  if (options.check && options.doctor) {
    std::println(stderr, "error: --check and --doctor are mutually exclusive");
    return EXIT_FAILURE;
  }

  if (options.doctor) {
    const std::expected<DoctorReport, std::string> report =
        runDoctor(*site, *htmlTemplates, options.proseDir);
    if (!report) {
      std::println(stderr, "doctor failed: {}", report.error());
      return EXIT_FAILURE;
    }

    // NOTE: This seems kinda extra
    if (!options.quiet) {
      std::println("s3g doctor, site status report");
      std::println("");
      std::println("  {} pages rendered", site->pages.size());
      std::println("  {} snippets compiled", htmlTemplates->size());

      if (!report->metadataWarnings.empty()) {
        std::println("");
        std::println("  {} warnings", report->metadataWarnings.size());
      }

      if (!report->brokenLinks.empty()) {
        std::println("");
        std::println("  {} errors", report->brokenLinks.size());
      }

      if (!report->accessibilityIssues.empty()) {
        std::println("");
        std::println("  {} accessibility issues",
                     report->accessibilityIssues.size());
      }
    }

    for (const MetadataWarning &warn : report->metadataWarnings) {
      std::println(stderr, "    {}: {}", warn.page, warn.message);
    }

    for (const auto &l : report->brokenLinks) {
      std::println(stderr, "    {}: broken link -> {}", l.sourcePage,
                   l.linkTarget);
    }

    for (const auto &issue : report->accessibilityIssues) {
      std::string severity;
      switch (issue.severity) {
        case IssueSeverity::Error:   severity = "error";   break;
        case IssueSeverity::Warning: severity = "warning"; break;
        case IssueSeverity::Info:    severity = "info";    break;
      }
      std::string location = issue.file;
      if (issue.line > 0) {
        location += ":" + std::to_string(issue.line);
        if (issue.column > 0) {
          location += ":" + std::to_string(issue.column);
        }
      }
      std::println(stderr, "    {} [{}] {}: {}", location, issue.rule,
                   severity, issue.message);
    }

    std::println("");
    std::println("{} link error(s), {} warning(s), {} issue(s)",
                 report->linkErrorCount, report->metadataWarningCount,
                 report->accessibilityErrorCount);

    if (report->linkErrorCount > 0 || report->accessibilityErrorCount > 0) {
      return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
  }

  const bool writeOutput = !options.check;
  const std::expected<void, std::string> generated = generateSite(
      *site, *htmlTemplates, options.output, options.proseDir, writeOutput);
  if (!generated) {
    std::println(stderr, "site generation failed: {}", generated.error());
    return EXIT_FAILURE;
  }

  const std::set<std::string> pagePaths = buildPagePaths(*site);
  const std::vector<LinkCheckResult> brokenLinks =
      checkInternalLinks(*site, pagePaths);
  const std::vector<LinkCheckResult> proseBrokenLinks =
      checkProseLinks(options.proseDir, pagePaths);
  std::vector<LinkCheckResult> allBrokenLinks = brokenLinks;
  allBrokenLinks.insert(allBrokenLinks.end(), proseBrokenLinks.begin(),
                        proseBrokenLinks.end());
  if (!allBrokenLinks.empty()) {
    for (const LinkCheckResult &link : allBrokenLinks) {
      std::println(stderr, "broken link in {}: {}", link.sourcePage,
                   link.linkTarget);
    }
    if (options.check) {
      checkPassed = false;
    }
    std::println(stderr, "WARNING: {} broken link(s) found",
                 allBrokenLinks.size());
  }

  const std::vector<MetadataWarning> metadataWarnings = checkMetadata(*site);
  if (!metadataWarnings.empty()) {
    for (const MetadataWarning &warn : metadataWarnings) {
      std::println(stderr, "metadata warning in {}: {}", warn.page,
                   warn.message);
    }
    if (options.check) {
      checkPassed = false;
    }
    std::println(stderr, "WARNING: {} metadata warning(s) found",
                 metadataWarnings.size());
  }

  if (!checkPassed) {
    return EXIT_FAILURE;
  }
  if (options.check) {
    if (!options.quiet) {
      std::println("validation passed");
    }
    return EXIT_SUCCESS;
  }
  if (!options.quiet) {
    std::println("rendered {} pages", site->pages.size());
  }

  const std::expected<void, std::string> copied =
      copyStatic(options.staticDir, options.output);
  if (!copied) {
    std::println(stderr, "failed to copy static files: {}", copied.error());
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
