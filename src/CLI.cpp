#include "CLI.hpp"
#include <CLI/CLI.hpp>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <print>
#include <string_view>
#include <system_error>
#include <vector>

/// @brief Parses command-line arguments via CLI11.
/// @param argc Argument count.
/// @param argv Argument values.
/// @return A CliOptions struct populated from the command line.
CliOptions parseArgs(int argc, char *argv[]) {
  CLI::App app{"S3G - Simple Static Site Generator"};
  app.set_version_flag("--version", S3G_VERSION);
  app.get_formatter()->column_width(40);
  CliOptions options;
  app.add_option("-t,--templates", options.templates,
                 "Sets directory to search for templates")
      ->default_val("./templates")
      ->type_name("PATH");

  app.add_option("-i,--input", options.input,
                 "Sets path to the yaml config the site is generated based on")
      ->default_val("./config.yaml")
      ->type_name("PATH");

  app.add_option("-o,--output", options.output, "Destination directory")
      ->default_val("./")
      ->type_name("PATH");

  app.add_flag("-I,--init", options.init, "Generate default examples");

  try {
    app.parse(argc, argv);
  } catch (const CLI::ParseError &e) {
    std::exit(app.exit(e));
  }
  return options;
}

/// @brief Checks whether a path exists, printing status info.
/// @param pathToCheck Path to run std::filesystem::exists() on.
/// @return true if the path exists; false if not found or on error
///         (the reason is printed to stderr).
bool isPathFound(std::string_view pathToCheck) {
  std::error_code pathEC;
  std::println("Checking for {}...", pathToCheck);
  if (std::filesystem::exists(pathToCheck, pathEC)) {
    std::println("{} found", pathToCheck);
    return true;
  }
  if (pathEC) {
    std::println(stderr, "Error while checking path {}: {}", pathToCheck,
                 pathEC.message());
  } else {
    std::println("{} not found", pathToCheck);
  }
  return false;
}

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
