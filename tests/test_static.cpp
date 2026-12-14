// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "TestDir.hpp"
#include "output/static.hpp"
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

TEST_CASE("listStaticFiles reports sorted site-relative paths") {
  TestDir source;
  writeTextFile(source.file("z.txt"), "z");
  std::filesystem::create_directories(source.file("assets"));
  writeTextFile(source.file("assets/a.txt"), "a");

  const std::expected<std::vector<std::string>, BuildError> paths =
      listStaticFiles(source.path());
  REQUIRE(paths.has_value());
  REQUIRE(paths->size() == 2);
  CHECK((*paths)[0] == "assets/a.txt");
  CHECK((*paths)[1] == "z.txt");

  TestDir missing;
  const std::expected<std::vector<std::string>, BuildError> empty =
      listStaticFiles(missing.file("nope"));
  REQUIRE(empty.has_value());
  CHECK(empty->empty());
}

TEST_CASE("copyStatic copies exactly the provided path list") {
  TestDir source;
  writeTextFile(source.file("listed.txt"), "listed");

  const std::expected<std::vector<std::string>, BuildError> paths =
      listStaticFiles(source.path());
  REQUIRE(paths.has_value());

  writeTextFile(source.file("unlisted.txt"), "unlisted");

  TestDir output;
  REQUIRE(copyStatic(source.path(), output.path(), *paths));
  CHECK(std::filesystem::exists(output.file("listed.txt")));
  CHECK_FALSE(std::filesystem::exists(output.file("unlisted.txt")));
}

TEST_CASE("copyStatic reports the paths it copied") {
  TestDir source;
  writeTextFile(source.file("style.css"), "body {}");
  std::filesystem::create_directories(source.file("sub"));
  writeTextFile(source.file("sub/image.txt"), "image");

  TestDir output;
  const std::expected<std::vector<std::string>, BuildError> copied =
      copyStatic(source.path(), output.path());
  REQUIRE(copied.has_value());
  CHECK(*copied == std::vector<std::string>{"style.css", "sub/image.txt"});
  CHECK(std::filesystem::exists(output.file("style.css")));
  CHECK(std::filesystem::exists(output.file("sub/image.txt")));
}
