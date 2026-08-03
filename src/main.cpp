#include "CLI.hpp"
#include "yaml.hpp"
#include <cstdio>
#include <cstdlib>
#include <print>
#include <string>

int main(int argc, char *argv[]) {
  const CliOptions options = parseArgs(argc, argv);

  const std::string folderPath = options.input.string();
  const std::string mainHtmlTemplatePath = folderPath + "/main.html";
  const std::string listItemTemplatePath = folderPath + "/listItem.html";
  const std::string projectListPath = folderPath + "/projects.yaml";

  if (!isPathFound(folderPath) || !isPathFound(mainHtmlTemplatePath) ||
      !isPathFound(listItemTemplatePath) || !isPathFound(projectListPath)) {
    std::println(
        stdout,
        "Path doesn't exist or insufficient privileges, stopping the program.");
    return EXIT_FAILURE;
  }

  std::vector<listItem> projectList = readYaml(projectListPath);
  if (projectList.empty()) {
    std::println(stdout,
                 "List is empty or can't be read, stopping the program.");
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
