#pragma once

#include <filesystem>
#include <string_view>
#include <vector>

struct CliOptions {
  std::filesystem::path templates{"./templates"};
  std::filesystem::path input{"./config.yaml"};
  std::filesystem::path output;
  bool init = false;
  bool help = false;
  bool version = false;
};

CliOptions parseArgs(int argc, char *argv[]);

bool isPathFound(std::string_view pathToCheck);

std::vector<std::filesystem::path>
findHtmlFiles(const std::filesystem::path &templatesDirectory);
