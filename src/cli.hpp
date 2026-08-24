// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

struct CliOptions {
  std::filesystem::path templates{"./templates"};
  std::filesystem::path input{"./config.yaml"};
  std::filesystem::path output{"./site"};
  std::filesystem::path staticDir{"./static"};
  std::filesystem::path proseDir{"./prose"};
  bool doctor{false};
  bool dumpTree{false};
  bool quiet{false};
};

std::expected<CliOptions, int> parseArgs(int argc, char *argv[]);

/// @brief Checks if a path exists.
/// @param pathToCheck Path to run std::filesystem::exists() on.
/// @return Whether the path exists, or why it could not be queried.
std::expected<bool, std::string> pathExists(std::string_view pathToCheck);
