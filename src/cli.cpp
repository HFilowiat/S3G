// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "cli.hpp"
#include <CLI/CLI.hpp>
#include <expected>
#include <filesystem>
#include <string_view>
#include <system_error>

namespace s3g {

/// @brief Parses command-line arguments via CLI11.
/// @param argc Argument count.
/// @param argv Argument values.
/// @return A CliOptions struct populated from the command line, or the exit
/// code for the caller
std::expected<s3g::CliOptions, int> parseArgs(int argc, char *argv[]) {
  CLI::App app{"S3G - Simple Static Site Generator"};
  app.set_version_flag("--version", S3G_VERSION);
  app.get_formatter()->column_width(40);
  s3g::CliOptions options;
  app.add_option("-t,--templates", options.templates,
                 "Sets directory to search for templates")
      ->default_val("./templates")
      ->type_name("PATH");

  app.add_option("-i,--input", options.input,
                 "Sets path to the yaml config the site is generated based on")
      ->default_val("./config.yaml")
      ->type_name("PATH");

  app.add_option("-o,--output", options.output, "Destination directory")
      ->default_val("./site")
      ->type_name("PATH");

  app.add_option("-s,--static", options.staticDir,
                 "Directory whose contents are copied directly into --output")
      ->default_val("./static")
      ->type_name("PATH");

  app.add_option("--prose", options.proseDir,
                 "Directory containing prose content files (markdown, text)")
      ->default_val("./prose")
      ->type_name("PATH");

  auto *doctorFlag =
      app.add_flag("--doctor", options.doctor, "Run full site audit");
  auto *dumpTreeFlag =
      app.add_flag("--dump-tree", options.dumpTree,
                   "Print the frame tree without writing output");

  doctorFlag->excludes(dumpTreeFlag);

  app.add_flag("--quiet", options.quiet, "Suppress progress output");

  try {
    app.parse(argc, argv);
  } catch (const CLI::ParseError &e) {
    return std::unexpected(app.exit(e));
  }
  return options;
}

namespace detail {

/// @brief Checks if a path exists.
/// @param pathToCheck Path to run std::filesystem::exists() on.
/// @return Whether the path exists, or why it could not be queried.
std::expected<bool, s3g::BuildError> pathExists(std::string_view pathToCheck) {
  std::error_code ec;
  const bool exists = std::filesystem::exists(pathToCheck, ec);
  if (ec) {
    return std::unexpected(s3g::BuildError{ec.message(), {}, 0, 0, 0});
  }
  return exists;
}

} // namespace detail
} // namespace s3g
