#include "CLI.hpp"
#include "scanner.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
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
  return EXIT_SUCCESS;
}
