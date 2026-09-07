// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "checker.hpp"
#include "cli.hpp"
#include "renderer.hpp"
#include "scanner.hpp"
#include "static.hpp"
#include "yaml.hpp"
#include <array>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <print>
#include <string>

namespace s3g {
namespace {

/// @brief Formats "path:line:column", omitting unknown coordinates.
/// @param file Path or snippet stem.
/// @param line One-based line, 0 when unknown.
/// @param column One-based column, 0 when unknown.
/// @return The formatted location string.
std::string formatLocation(const std::string &file, size_t line,
                           size_t column) {
  std::string location = file;
  if (line > 0) {
    location += ":" + std::to_string(line);
    if (column > 0) {
      location += ":" + std::to_string(column);
    }
  }
  return location;
}

/// @brief Formats one template soundness finding for display.
/// @param warning Finding to format.
/// @return "snippet:L:C"/"config" plus the finding sentence and any hint.
std::string formatSoundness(const SoundnessWarning &warning) {
  const std::string &where =
      warning.snippet.empty()
          ? std::string{"config"}
          : formatLocation(warning.snippet, warning.line, warning.column);
  std::string text = where + ": " + (warning.isSlot ? "slot '" : "value '") +
                     warning.name + "' is never " +
                     (warning.missing ? "provided" : "referenced");
  if (!warning.hint.empty()) {
    text += " (" + warning.hint + ")";
  }
  return text;
}

/// @brief Verifies a required input path exists.
/// @param role Human readable role used in messages ("templates directory").
/// @param path Path to verify.
/// @param quiet Suppress progress output.
/// @return void on success, or a ready-to-display failure reason.
std::expected<void, BuildError> requirePath(const std::string &role,
                                            const std::filesystem::path &path,
                                            bool quiet) {
  if (!quiet) {
    std::println("checking for {}...", path.string());
  }
  const std::expected<bool, BuildError> found =
      detail::pathExists(path.string());
  if (!found) {
    return std::unexpected(
        wrapError(found, "can't access " + role + " '" + path.string() + "'"));
  }
  if (!*found) {
    return std::unexpected(
        BuildError{role + " '" + path.string() + "' not found", {}, 0, 0, 0});
  }
  if (!quiet) {
    std::println("{} found", path.string());
  }
  return {};
}

} // namespace
} // namespace s3g

int main(int argc, char *argv[]) {
  using namespace s3g; /// NOTE: This is just lazy, I've got to add it to
                       /// everything here at somepoint
  const std::expected<CliOptions, int> parsedArgs = parseArgs(argc, argv);
  if (!parsedArgs) {
    return parsedArgs.error();
  }
  const s3g::CliOptions &options = *parsedArgs;

  if (const std::expected<void, s3g::BuildError> templatesOk = s3g::requirePath(
          "templates directory", options.templates, options.quiet);
      !templatesOk) {
    std::println(stderr, "{}", templatesOk.error().formatted());
    return EXIT_FAILURE;
  }
  if (const std::expected<void, s3g::BuildError> inputOk =
          s3g::requirePath("site config", options.input, options.quiet);
      !inputOk) {
    std::println(stderr, "{}", inputOk.error().formatted());
    return EXIT_FAILURE;
  }

  const std::expected<ScanResult, s3g::BuildError> htmlTemplates =
      s3g::findHtmlFiles(options.templates);
  if (!htmlTemplates) {
    std::println(stderr, "{}", htmlTemplates.error().formatted());
    return EXIT_FAILURE;
  }

  if (!options.quiet) {
    for (const std::filesystem::path &truncated :
         htmlTemplates->truncatedDirectories) {
      std::println(stderr,
                   "warning: template scan stopped at depth {}, skipping {}",
                   kMaxScanDepth, truncated.string());
    }
  }

  if (!options.quiet) {
    std::println("found {} .html files", htmlTemplates->htmlFiles.size());
  }

  if (htmlTemplates->htmlFiles.empty()) {
    std::println(stderr, "no HTML templates found in {}",
                 options.templates.string());
    return EXIT_FAILURE;
  }

  const std::expected<SiteConfig, s3g::BuildError> site =
      parseConfig(options.input.string());
  if (!site) {
    // failed to parse config
    std::println(stderr, "{}: {}", options.input.string(),
                 site.error().formatted());
    return EXIT_FAILURE;
  }
  if (!options.quiet) {
    std::println("parsed {} pages", site->pages.size());
  }

  if (options.dumpTree) {
    const std::expected<SiteFrames, s3g::BuildError> frames =
        buildSiteFrames(*site, options.proseDir);
    if (!frames) {
      std::println(stderr, "{}", frames.error().formatted());
      return EXIT_FAILURE;
    }
    std::print("{}", serializeSiteFrames(*site, *frames));
    return EXIT_SUCCESS;
  }

  const std::expected<SnippetSet, s3g::BuildError> snippets =
      loadSnippets(htmlTemplates->htmlFiles);
  if (!snippets) {
    std::println(stderr, "{}", snippets.error().formatted());
    return EXIT_FAILURE;
  }
  if (!options.quiet) {
    std::println("compiled {} snippets", snippets->nodes.size());
  }

  if (options.doctor) {
    const std::expected<DoctorReport, s3g::BuildError> report =
        runDoctor(*site, *snippets, options.proseDir);
    if (!report) {
      std::println(stderr, "{}", report.error().formatted());
      return EXIT_FAILURE;
    }

    if (!options.quiet) {
      std::println("s3g doctor, site status report");
      std::println("  {} pages rendered", site->pages.size());

      const auto section = [](size_t count, std::string_view label) {
        if (count > 0) {
          std::println("");
          std::println("  {} {}", count, label);
        }
      };
      section(report->audit.metadataWarnings.size(), "warnings");
      section(report->audit.brokenLinks.size(), "errors");
      section(static_cast<size_t>(report->accessibilityErrorCount),
              "accessibility error(s)");
      section(static_cast<size_t>(report->accessibilityWarningCount),
              "accessibility warning(s)");
      section(report->audit.soundnessWarnings.size(),
              "template soundness finding(s)");
    }

    for (const MetadataWarning &warn : report->audit.metadataWarnings) {
      std::println(stderr, "    {}: {}", warn.page, warn.message);
    }

    for (const auto &l : report->audit.brokenLinks) {
      std::println(stderr, "    {}: broken link -> {}", l.sourcePage,
                   l.linkTarget);
    }

    for (const auto &issue : report->accessibilityIssues) {
      static constexpr std::array severityNames{"error", "warning", "info"};
      const std::string location =
          formatLocation(issue.file, issue.line, issue.column);
      std::println(stderr, "    {} [{}] {}: {}", location, issue.rule,
                   severityNames[static_cast<size_t>(issue.severity)],
                   issue.message);
    }

    for (const SoundnessWarning &warning : report->audit.soundnessWarnings) {
      std::println(stderr, "    {}", formatSoundness(warning));
    }

    std::println("");
    std::println("{} link error(s), {} metadata warning(s), {} accessibility "
                 "error(s), {} accessibility warning(s)",
                 report->linkErrorCount, report->metadataWarningCount,
                 report->accessibilityErrorCount,
                 report->accessibilityWarningCount);

    if (report->linkErrorCount > 0 || report->accessibilityErrorCount > 0) {
      return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
  }

  const std::expected<s3g::SiteFrames, s3g::BuildError> frames =
      s3g::buildSiteFrames(*site, options.proseDir);
  if (!frames) {
    std::println(stderr, "{}", frames.error().formatted());
    return EXIT_FAILURE;
  }

  const std::expected<void, s3g::BuildError> generated =
      s3g::generateSite(*site, *snippets, options.output, *frames);
  if (!generated) {
    std::println(stderr, "{}", generated.error().formatted());
    return EXIT_FAILURE;
  }

  const AuditReport audit =
      s3g::runAudit(*site, *snippets, options.proseDir, &*frames);

  if (!audit.brokenLinks.empty()) {
    for (const LinkCheckResult &link : audit.brokenLinks) {
      std::println(stderr, "broken link in {}: {}", link.sourcePage,
                   link.linkTarget);
    }
    std::println(stderr, "WARNING: {} broken link(s) found",
                 audit.brokenLinks.size());
  }

  if (!audit.metadataWarnings.empty()) {
    for (const MetadataWarning &warn : audit.metadataWarnings) {
      std::println(stderr, "metadata warning in {}: {}", warn.page,
                   warn.message);
    }
    std::println(stderr, "WARNING: {} metadata warning(s) found",
                 audit.metadataWarnings.size());
  }

  if (!audit.soundnessWarnings.empty()) {
    for (const SoundnessWarning &warning : audit.soundnessWarnings) {
      std::println(stderr, "template soundness: {}", formatSoundness(warning));
    }
    std::println(stderr, "WARNING: {} template soundness finding(s)",
                 audit.soundnessWarnings.size());
  }

  if (!options.quiet) {
    std::println("rendered {} pages", site->pages.size());
  }

  const std::expected<void, s3g::BuildError> copied =
      s3g::copyStatic(options.staticDir, options.output);
  if (!copied) {
    std::println(stderr, "{}", copied.error().formatted());
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
