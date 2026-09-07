// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "TestDir.hpp"
#include "cli.hpp"
#include <doctest/doctest.h>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

using namespace s3g;

namespace {
/// @brief Runs parseArgs with a list of arguments
/// @param arguments Command line arguemnts, without the executable name.
/// @return the parsed options.
std::expected<CliOptions, int> parse(std::vector<std::string> arguments) {
  std::vector<char *> argv;
  argv.reserve(arguments.size() + 1);
  std::string programName{"s3g"};
  argv.push_back(programName.data());
  for (std::string &argument : arguments) {
    argv.push_back(argument.data());
  }
  return parseArgs(static_cast<int>(argv.size()), argv.data());
}

CliOptions parseOk(std::vector<std::string> arguments) {
  const std::expected<CliOptions, int> result = parse(std::move(arguments));
  REQUIRE(result.has_value());
  return *result;
}
} // namespace

TEST_CASE("CLI defaults") {
  const CliOptions options = parseOk({});
  CHECK(options.templates == std::filesystem::path{"./templates"});
  CHECK(options.input == std::filesystem::path{"./config.yaml"});
  CHECK(options.output == std::filesystem::path{"./site"});
  CHECK(options.staticDir == std::filesystem::path{"./static"});
};

TEST_CASE("CLI overrides - short form") {
  const CliOptions options =
      parseOk({"-t", "tpl", "-i", "cfg.yaml", "-o", "out", "-s", "assets"});
  CHECK(options.templates == std::filesystem::path{"tpl"});
  CHECK(options.input == std::filesystem::path{"cfg.yaml"});
  CHECK(options.output == std::filesystem::path{"out"});
  CHECK(options.staticDir == std::filesystem::path{"assets"});
};

TEST_CASE("CLI overrides - long form") {
  const CliOptions options =
      parseOk({"--templates", "tpl", "--input", "cfg.yaml", "--output", "out",
               "--static", "assets"});
  CHECK(options.templates == std::filesystem::path{"tpl"});
  CHECK(options.input == std::filesystem::path{"cfg.yaml"});
  CHECK(options.output == std::filesystem::path{"out"});
  CHECK(options.staticDir == std::filesystem::path{"assets"});
};

TEST_CASE("CLI --help exits cleanly") {
  const std::expected<CliOptions, int> result = parse({"--help"});
  REQUIRE_FALSE(result.has_value());
  CHECK(result.error() == 0);
}

TEST_CASE("CLI --version exits cleanly") {
  const std::expected<CliOptions, int> result = parse({"--version"});
  REQUIRE_FALSE(result.has_value());
  CHECK(result.error() == 0);
}

TEST_CASE("CLI rejects unknown flags") {
  const std::expected<CliOptions, int> result = parse({"--bogus"});
  REQUIRE_FALSE(result.has_value());
  CHECK(result.error() != 0);
}

TEST_CASE("CLI rejects stray positional arguments") {
  const std::expected<CliOptions, int> result = parse({"index.html"});
  REQUIRE_FALSE(result.has_value());
  CHECK(result.error() != 0);
}

TEST_CASE("pathExists") {
  TestDir directory;
  writeTextFile(directory.file("present.txt"), "x");

  const std::expected<bool, s3g::BuildError> present =
      detail::pathExists(directory.file("present.txt").string());
  REQUIRE(present.has_value());
  CHECK(*present);

  const std::expected<bool, s3g::BuildError> missing =
      detail::pathExists(directory.file("missing.txt").string());
  REQUIRE(missing.has_value());
  CHECK_FALSE(*missing);
}
