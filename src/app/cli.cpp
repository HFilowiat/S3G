// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "app/cli.hpp"
#include <CLI/CLI.hpp>
#include <expected>

namespace s3g {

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
                 "Directory containing prose content files (markdown)")
      ->default_val("./prose")
      ->type_name("PATH");

  CLI::Option *doctorOption =
      app.add_flag("--doctor", options.doctor, "Run full site audit");

  CLI::Option *graphOption =
      app.add_flag("--graph", options.graph,
                   "Print the site graph as JSON and exit");

  CLI::Option *explainOption =
      app.add_option("--explain", options.explain,
                     "Explain a page's origin, inputs and relationships")
          ->type_name("PATH");

  graphOption->excludes(explainOption)->excludes(doctorOption);
  explainOption->excludes(graphOption)->excludes(doctorOption);

  app.add_flag("--drafts", options.drafts,
               "Include collection entries marked draft");

  app.add_flag("--strict,--fail-on-warnings", options.strict,
               "Treat warnings as build failures");

  app.add_flag("--clean", options.clean,
               "Remove the output directory before building");

  app.add_flag("--quiet", options.quiet, "Suppress progress output");

  CLI::Option *serveOption =
      app.add_flag("--serve", options.serve,
                   "Build, serve and watch the output directory");
  app.add_option("--host", options.host, "Host to bind for --serve")
      ->default_val("127.0.0.1")
      ->type_name("HOST");
  app.add_option("--port", options.port, "Port to bind for --serve")
      ->default_val(8080)
      ->check(CLI::Range(1, 65535));
  serveOption->excludes(graphOption, explainOption);

  CLI::App *initCommand =
      app.add_subcommand("init", "Create a starter site");
  initCommand
      ->add_option("directory", options.initDir, "Destination directory")
      ->required()
      ->type_name("PATH");
  initCommand->add_flag("--force", options.force,
                        "Overwrite starter files that already exist");

  try {
    app.parse(argc, argv);
  } catch (const CLI::ParseError &e) {
    return std::unexpected(app.exit(e));
  }
  options.init = app.got_subcommand(initCommand);
  return options;
}

} // namespace s3g
