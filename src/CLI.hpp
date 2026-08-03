#pragma once

#include <filesystem>
#include <string_view>

struct CliOptions {
  std::filesystem::path input{"./template"};
  std::filesystem::path output;
  bool init = false;
  bool help = false;
  bool version = false;
};

CliOptions parseArgs(int argc, char *argv[]);

bool isPathFound(std::string_view pathToCheck);
