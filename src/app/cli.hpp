// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include <expected>
#include <filesystem>
#include <string>

namespace s3g {

struct CliOptions {
  std::filesystem::path templates;
  std::filesystem::path input;
  std::filesystem::path output;
  std::filesystem::path staticDir;
  std::filesystem::path proseDir;
  std::filesystem::path initDir;
  std::string explain;
  std::string host{"127.0.0.1"};
  int port{8080};
  bool serve{false};
  bool doctor{false};
  bool drafts{false};
  bool quiet{false};
  bool strict{false};
  bool clean{false};
  bool graph{false};
  bool init{false};
  bool force{false};
};

std::expected<CliOptions, int> parseArgs(int argc, char *argv[]);

} // namespace s3g
