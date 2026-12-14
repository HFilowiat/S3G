// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "app/cli.hpp"
#include "config/site.hpp"
#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace s3g {

/// @brief Result of one serve-mode build attempt.
struct ServeBuildReport {
  AuditReport audit;
  std::string previousWarning;
  std::string error; ///< Parse, render or write failure.
  size_t pageCount{0};
  std::string pageKindSummary;
  bool wroteOutput{false};
};

/// @brief Status exposed to the browser overlay.
struct ServeStatus {
  size_t buildId{0};
  bool wroteOutput{true};
  bool blocked{false};
  size_t errorCount{0};
  size_t warningCount{0};
  size_t pageCount{0};
  std::string pageKindSummary;
  std::string error;
  std::vector<std::string> findings;
};

/// @brief Build callback used by the dev server.
using ServeBuildCallback = std::function<ServeBuildReport()>;

/// @brief Resolves a request path to a file below the output directory.
/// @param outputRoot Output directory.
/// @param urlPath Request path, already percent-decoded.
/// @return The resolved regular file, or nullopt when missing or unsafe.
std::optional<std::filesystem::path>
resolveServePath(const std::filesystem::path &outputRoot,
                 std::string_view urlPath);

/// @brief Injects the live-reload script into an HTML document.
/// @param html HTML contents.
/// @param buildId Build id the page was rendered from.
/// @return HTML with the script before </body>, or appended when absent.
std::string injectReloadScript(std::string html, size_t buildId);

/// @brief Serializes serve status for the browser overlay.
/// @param status Current status.
/// @return JSON ending in a newline.
std::string formatServeStatusJson(const ServeStatus &status);

/// @brief Builds, serves and watches a site until the server stops.
/// @param options Parsed command line options.
/// @param build Build callback. It should not print progress.
/// @return EXIT_SUCCESS, or EXIT_FAILURE when the server cannot start.
int runServe(const CliOptions &options, const ServeBuildCallback &build);

} // namespace s3g
