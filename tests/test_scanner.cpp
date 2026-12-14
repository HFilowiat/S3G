// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "TestDir.hpp"
#include "render/scanner.hpp"
#include <doctest/doctest.h>
#include <expected>
#include <filesystem>
#include <vector>

using namespace s3g;

TEST_CASE("findHtmlFiles finds .html") {
  TestDir directory;
  writeTextFile(directory.file("a.html"), "");
  writeTextFile(directory.file("b.txt"), "");
  std::filesystem::create_directories(directory.file("sub"));
  writeTextFile(directory.file("sub/c.html"), "");

  const std::expected<ScanResult, s3g::BuildError> result =
      findHtmlFiles(directory.path());

  REQUIRE(result.has_value());

  const std::vector<std::filesystem::path> &found = result->htmlFiles;
  CHECK(found.size() == 2);

  bool sawA = false;
  bool sawC = false;
  for (const std::filesystem::path &path : found) {
    sawA = sawA || path.filename() == std::filesystem::path{"a.html"};
    sawC = sawC || path.filename() == std::filesystem::path{"c.html"};
    CHECK(path.extension() == std::filesystem::path{".html"});
  }
  CHECK(sawA);
  CHECK(sawC);
}

TEST_CASE("findHtmlFiles on empty directory") {
  TestDir directory;

  const std::expected<ScanResult, s3g::BuildError> result =
      findHtmlFiles(directory.path());

  REQUIRE(result.has_value());

  CHECK(result->htmlFiles.empty());
  CHECK(result->truncatedDirectories.empty());
}

TEST_CASE("findHtmlFiles on non-existent directory") {
  const std::filesystem::path bogus = "/tmp/s3g_nonexistent_dir_abc123";
  const std::expected<ScanResult, s3g::BuildError> result = findHtmlFiles(bogus);

  CHECK_FALSE(result.has_value());
  CHECK(result.error().formatted().find("can't scan") != std::string::npos);
}

TEST_CASE("findHtmlFiles respects the depth cap") {
  TestDir directory;
  std::filesystem::create_directories(directory.file("l1/l2/l3/l4/l5/l6"));
  writeTextFile(directory.file("shallow.html"), "");
  writeTextFile(directory.file("l1/l2/l3/l4/l5/border.html"), "");
  writeTextFile(
      directory.file("l1/l2/l3/l4/l5/l6/too_greedily_and_too_deep.html"), "");

  const std::expected<ScanResult, s3g::BuildError> result =
      findHtmlFiles(directory.path());

  REQUIRE(result.has_value());

  const std::vector<std::filesystem::path> &found = result->htmlFiles;

  CHECK(found.size() == 2);
  for (const std::filesystem::path &path : found) {
    CHECK(path.filename() !=
          std::filesystem::path{"too_greedily_and_too_deep.html"});
  }

  REQUIRE(result->truncatedDirectories.size() == 1);
  CHECK(result->truncatedDirectories.front().filename() ==
        std::filesystem::path{"l6"});
}
