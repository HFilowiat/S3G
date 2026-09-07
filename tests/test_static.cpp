// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "TestDir.hpp"
#include "static.hpp"
#include <doctest/doctest.h>
#include <filesystem>
#include <string>

using namespace s3g;

TEST_CASE("copyStatic copies files") {
  TestDir source;
  writeTextFile(source.file("style.css"), "body {}");

  std::filesystem::create_directories(source.file("sub"));
  writeTextFile(source.file("sub/img.txt"), "data");

  TestDir output;
  REQUIRE(copyStatic(source.path(), output.path()));

  const std::filesystem::path copiedStyle = output.file("style.css");
  const std::filesystem::path copiedImage = output.file("sub/img.txt");

  REQUIRE(std::filesystem::exists(copiedStyle));
  REQUIRE(std::filesystem::exists(copiedImage));

  CHECK(readTextFile(copiedStyle) == "body {}");
  CHECK(readTextFile(copiedImage) == "data");
}

TEST_CASE("copyStatic overwrites existing files") {
  TestDir source;
  writeTextFile(source.file("style.css"), "body { color: red; }");

  TestDir output;
  writeTextFile(output.file("style.css"), "old");

  REQUIRE(copyStatic(source.path(), output.path()));

  CHECK(readTextFile(output.file("style.css")) == "body { color: red; }");
}

TEST_CASE("copyStatic succeeds when the source is missing") {
  TestDir directory;
  const std::filesystem::path missing = directory.file("no_such_dir");

  REQUIRE(copyStatic(missing, directory.path()));

  CHECK(std::filesystem::is_empty(directory.path()));
}
