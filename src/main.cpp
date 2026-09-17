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
        BuildError{role + " '" + path.string() + "' not found"});
  }
  if (!quiet) {
    std::println("{} found", path.string());
  }
  return {};
}

/// @brief Prints an error to stderr and returns the failure exit code.
/// @param error Reason printed on its own line.
/// @return EXIT_FAILURE.
int fail(const BuildError &error) {
  std::println(stderr, "{}", error.formatted());
  return EXIT_FAILURE;
}

/// @brief Everything common to every command mode: the template scan and the
/// parsed site config.
struct LoadedInput {
  ScanResult htmlFiles;
  SiteConfig site;
};

/// @brief Verifies templates and config paths, scans for templates and parses
/// the config, printing progress and truncated-scan notices along the way.
/// @param options Parsed command line options.
/// @return The loaded inputs, ready for a command mode.
std::expected<LoadedInput, BuildError> loadInput(const CliOptions &options) {
  const std::expected<void, BuildError> templatesOk =
      requirePath("templates directory", options.templates, options.quiet);
  if (!templatesOk) {
    return std::unexpected(templatesOk.error());
  }
  const std::expected<void, BuildError> inputOk =
      requirePath("site config", options.input, options.quiet);
  if (!inputOk) {
    return std::unexpected(inputOk.error());
  }

  const std::expected<ScanResult, BuildError> htmlTemplates =
      findHtmlFiles(options.templates);
  if (!htmlTemplates) {
    return std::unexpected(htmlTemplates.error());
  }

  if (!options.quiet) {
    for (const std::filesystem::path &truncated :
         htmlTemplates->truncatedDirectories) {
      std::println(stderr,
                   "warning: template scan stopped at depth {}, skipping {}",
                   kMaxScanDepth, truncated.string());
    }
    std::println("found {} .html files", htmlTemplates->htmlFiles.size());
  }

  if (htmlTemplates->htmlFiles.empty()) {
    return std::unexpected(
        BuildError{"no HTML templates found in " + options.templates.string()});
  }

  const std::expected<SiteConfig, BuildError> site =
      parseConfig(options.input.string());
  if (!site) {
    return std::unexpected(
        BuildError{options.input.string() + ": " + site.error().formatted()});
  }
  if (!options.quiet) {
    std::println("parsed {} pages", site->pages.size());
  }

  return LoadedInput{*htmlTemplates, *site};
}

/// @brief Compiles the found templates into a snippet set.
/// @param input Loaded template scan.
/// @param quiet Suppress progress output.
/// @return The compiled snippets.
std::expected<SnippetSet, BuildError> loadSnippetSet(const LoadedInput &input,
                                                     bool quiet) {
  const std::expected<SnippetSet, BuildError> snippets =
      loadSnippets(input.htmlFiles.htmlFiles);
  if (!snippets) {
    return std::unexpected(snippets.error());
  }
  if (!quiet) {
    std::println("compiled {} snippets", snippets->nodes.size());
  }
  return snippets;
}

/// @brief Prints the assembled frame tree without writing output.
/// @param options Parsed command line options.
/// @param input Loaded template scan and site config.
/// @return EXIT_SUCCESS.
int runDumpTree(const CliOptions &options, const LoadedInput &input) {
  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(input.site, options.proseDir);
  if (!frames) {
    return fail(wrapError(frames, "render failed").error());
  }
  std::print("{}", serializeSiteFrames(input.site, *frames));
  return EXIT_SUCCESS;
}

/// @brief Runs the full site audit and prints its report.
/// @param options Parsed command line options.
/// @param input Loaded template scan and site config.
/// @return EXIT_FAILURE when findings exceed the error budget, else success.
int runDoctorCmd(const CliOptions &options, const LoadedInput &input) {
  const std::expected<SnippetSet, BuildError> snippets =
      loadSnippetSet(input, options.quiet);
  if (!snippets) {
    return fail(snippets.error());
  }

  const std::expected<DoctorReport, BuildError> report =
      runDoctor(input.site, *snippets, options.proseDir);
  if (!report) {
    return fail(report.error());
  }

  if (!options.quiet) {
    std::println("s3g doctor, site status report");
    std::println("  {} pages rendered", input.site.pages.size());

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
    static constexpr std::array severityNames{"error", "warning"};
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

/// @brief Renders the site into the output directory, reports audit findings
/// and copies static assets over the rendered site.
/// @param options Parsed command line options.
/// @param input Loaded template scan and site config.
/// @return EXIT_SUCCESS.
int runGenerate(const CliOptions &options, const LoadedInput &input) {
  const std::expected<SnippetSet, BuildError> snippets =
      loadSnippetSet(input, options.quiet);
  if (!snippets) {
    return fail(snippets.error());
  }

  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(input.site, options.proseDir);
  if (!frames) {
    return fail(wrapError(frames, "render failed").error());
  }

  const std::expected<RenderResult, BuildError> rendered =
      renderSite(input.site, *snippets, *frames);
  if (!rendered) {
    return fail(wrapError(rendered, "render failed").error());
  }

  const std::expected<void, BuildError> generated =
      writeRenderedPages(rendered->pages, options.output);
  if (!generated) {
    return fail(generated.error());
  }

  const AuditReport audit =
      runAudit(input.site, *snippets, options.proseDir, rendered->events);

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
    std::println("rendered {} pages", input.site.pages.size());
  }

  const std::expected<void, BuildError> copied =
      copyStatic(options.staticDir, options.output);
  if (!copied) {
    return fail(copied.error());
  }

  return EXIT_SUCCESS;
}

} // namespace
} // namespace s3g

int main(int argc, char *argv[]) {

  const std::expected<s3g::CliOptions, int> parsedArgs =
      s3g::parseArgs(argc, argv);
  if (!parsedArgs) {
    return parsedArgs.error();
  }
  const s3g::CliOptions &options = *parsedArgs;

  const std::expected<s3g::LoadedInput, s3g::BuildError> loaded =
      s3g::loadInput(options);
  if (!loaded) {
    return s3g::fail(loaded.error());
  }
  const s3g::LoadedInput &input = *loaded;

  if (options.dumpTree) {
    return s3g::runDumpTree(options, input);
  }
  if (options.doctor) {
    return s3g::runDoctorCmd(options, input);
  }
  return s3g::runGenerate(options, input);
}
