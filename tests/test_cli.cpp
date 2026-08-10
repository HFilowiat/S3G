// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Fifrok

#include "CLI.hpp"
#include "TestDir.hpp"
#include <doctest/doctest.h>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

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

// NOTE: parseArgs calls std::exit(app.exit()) on any CLI::ParseError, this
// would kill the test binary.
// TODO: a small refactor: have parseArgs return a parse result (eg,
// std::optional<CliOptions>) or throw and let main call app.exit
// NOTE: This test seems kinda useless but goes along with the rules I remember
// from my uni course about testing
// TODO: research proper testing methodology, correct this if needed
TEST_CASE("CLI defaults") {
  const CliOptions options = parseOk({});
  CHECK(options.templates == std::filesystem::path{"./templates"});
  CHECK(options.input == std::filesystem::path{"./config.yaml"});
  CHECK(options.output == std::filesystem::path{"./"});
  CHECK(options.staticDir == std::filesystem::path{"./static"});
  CHECK_FALSE(options.init);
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

TEST_CASE("CLI init flag") {
  const CliOptions options = parseOk({"-I"});
  CHECK(options.init);
}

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
  CHECK(pathExists(directory.file("present.txt").string()));
  CHECK_FALSE(pathExists(
      directory.file("missing.txt").string())); // check not found path
}
