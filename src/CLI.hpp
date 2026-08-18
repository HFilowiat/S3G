// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Fifrok
#pragma once

#include <expected>
#include <filesystem>
#include <string_view>

struct CliOptions {
  std::filesystem::path templates{"./templates"};
  std::filesystem::path input{"./config.yaml"};
  std::filesystem::path output;
  std::filesystem::path staticDir{"./static"};
  std::filesystem::path proseDir{"./prose"};
  bool init = false;
};

std::expected<CliOptions, int> parseArgs(int argc, char *argv[]);

bool pathExists(std::string_view pathToCheck);
