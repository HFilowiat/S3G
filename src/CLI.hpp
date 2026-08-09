// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Fifrok
#pragma once

#include <filesystem>
#include <string_view>

struct CliOptions {
  std::filesystem::path templates{"./templates"};
  std::filesystem::path input{"./config.yaml"};
  std::filesystem::path output;
  std::filesystem::path staticDir{"./static"};
  bool init = false;
  bool help = false;
  bool version = false;
};

CliOptions parseArgs(int argc, char *argv[]);

bool isPathFound(std::string_view pathToCheck);
