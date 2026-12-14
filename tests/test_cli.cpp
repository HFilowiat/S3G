// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "TestDir.hpp"
#include "app/cli.hpp"
#include "core/filesystem.hpp"
#include <doctest/doctest.h>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

using namespace s3g;

namespace {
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
  CHECK_FALSE(options.drafts);
  CHECK_FALSE(options.strict);
  CHECK_FALSE(options.clean);
  CHECK_FALSE(options.graph);
  CHECK_FALSE(options.serve);
  CHECK_FALSE(options.init);
  CHECK_FALSE(options.force);
  CHECK(options.host == "127.0.0.1");
  CHECK(options.port == 8080);
  CHECK(options.explain.empty());
};

TEST_CASE("CLI --serve composes with --doctor") {
  const CliOptions options = parseOk({"--serve", "--doctor"});
  CHECK(options.serve);
  CHECK(options.doctor);
  CHECK(options.host == "127.0.0.1");
  CHECK(options.port == 8080);

  const CliOptions custom =
      parseOk({"--serve", "--host", "0.0.0.0", "--port", "9000"});
  CHECK(custom.serve);
  CHECK(custom.host == "0.0.0.0");
  CHECK(custom.port == 9000);

  CHECK_FALSE(parse({"--serve", "--graph"}).has_value());
  CHECK_FALSE(parse({"--serve", "--explain", "index.html"}).has_value());
};

TEST_CASE("CLI init selects the starter command") {
  const CliOptions options = parseOk({"init", "my-site"});
  CHECK(options.init);
  CHECK(options.initDir == std::filesystem::path{"my-site"});
  CHECK_FALSE(options.force);

  const CliOptions forced = parseOk({"init", "my-site", "--force"});
  CHECK(forced.init);
  CHECK(forced.force);
  CHECK(forced.initDir == std::filesystem::path{"my-site"});

  CHECK_FALSE(parse({"init"}).has_value());
};

TEST_CASE("CLI --graph and --explain select inspection modes") {
  const CliOptions graph = parseOk({"--graph"});
  CHECK(graph.graph);
  CHECK(graph.explain.empty());

  const CliOptions explain =
      parseOk({"--explain", "blog/one.html"});
  CHECK_FALSE(explain.graph);
  CHECK(explain.explain == "blog/one.html");

  CHECK_FALSE(parse({"--graph", "--explain", "blog/one.html"}).has_value());
  CHECK_FALSE(parse({"--graph", "--doctor"}).has_value());
};

TEST_CASE("CLI --drafts includes drafts") {
  const CliOptions options = parseOk({"--drafts"});
  CHECK(options.drafts);
  const CliOptions withOtherOptions =
      parseOk({"--drafts", "--quiet", "-o", "out"});
  CHECK(withOtherOptions.drafts);
  CHECK(withOtherOptions.quiet);
  CHECK(withOtherOptions.output == std::filesystem::path{"out"});
};

TEST_CASE("CLI --strict and --clean enable the output policies") {
  const CliOptions strict = parseOk({"--strict"});
  CHECK(strict.strict);
  CHECK_FALSE(strict.clean);

  const CliOptions clean = parseOk({"--clean"});
  CHECK(clean.clean);
  CHECK_FALSE(clean.strict);

  const CliOptions both =
      parseOk({"--strict", "--clean", "--quiet", "-o", "out"});
  CHECK(both.strict);
  CHECK(both.clean);
  CHECK(both.quiet);
  CHECK(both.output == std::filesystem::path{"out"});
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
      pathExists(directory.file("present.txt").string());
  REQUIRE(present.has_value());
  CHECK(*present);

  const std::expected<bool, s3g::BuildError> missing =
      pathExists(directory.file("missing.txt").string());
  REQUIRE(missing.has_value());
  CHECK_FALSE(*missing);
}
