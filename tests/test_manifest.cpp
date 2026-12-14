// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "TestDir.hpp"
#include "output/manifest.hpp"
#include <doctest/doctest.h>
#include <expected>
#include <filesystem>
#include <string>
#include <system_error>

using namespace s3g;

TEST_CASE("manifest round-trips sorted outputs") {
  TestDir directory;
  Manifest manifest;
  manifest.outputs = {"blog/post.html", "about.html", "style.css"};

  REQUIRE(writeManifest(directory.path(), manifest).has_value());
  const std::expected<Manifest, BuildError> read =
      readManifest(directory.path());
  REQUIRE(read.has_value());
  CHECK(read->version == 1);
  CHECK(read->outputs == manifest.outputs);
  CHECK(read->outputs.size() == 3);
}

TEST_CASE("readManifest treats a missing manifest as empty") {
  TestDir directory;
  const std::expected<Manifest, BuildError> read =
      readManifest(directory.path());
  REQUIRE(read.has_value());
  CHECK(read->outputs.empty());
}

TEST_CASE("writeManifest normalizes output paths and excludes itself") {
  TestDir directory;
  Manifest manifest;
  manifest.outputs = {"./blog/post.html"};

  REQUIRE(writeManifest(directory.path(), manifest).has_value());
  const std::expected<Manifest, BuildError> read =
      readManifest(directory.path());
  REQUIRE(read.has_value());
  CHECK(read->outputs.contains("blog/post.html"));
  CHECK_FALSE(read->outputs.contains(std::string{manifestFileName}));
}

TEST_CASE("writeManifest rejects unsafe paths") {
  TestDir directory;
  Manifest absolute;
  absolute.outputs = {"/etc/passwd"};
  CHECK_FALSE(writeManifest(directory.path(), absolute).has_value());

  Manifest escaping;
  escaping.outputs = {"../outside.html"};
  CHECK_FALSE(writeManifest(directory.path(), escaping).has_value());

  Manifest self;
  self.outputs = {std::string{manifestFileName}};
  CHECK_FALSE(writeManifest(directory.path(), self).has_value());
}

TEST_CASE("readManifest rejects malformed manifests") {
  TestDir directory;
  const std::filesystem::path path = directory.file(manifestFileName);

  writeTextFile(path, "not json");
  CHECK_FALSE(readManifest(directory.path()).has_value());

  writeTextFile(path, R"({"version":2,"generator":"s3g","outputs":[]})");
  CHECK_FALSE(readManifest(directory.path()).has_value());

  writeTextFile(path, R"({"version":1,"generator":"other","outputs":[]})");
  CHECK_FALSE(readManifest(directory.path()).has_value());

  writeTextFile(
      path, R"({"version":1,"generator":"s3g","outputs":["../x.html"]})");
  CHECK_FALSE(readManifest(directory.path()).has_value());

  writeTextFile(
      path, R"({"version":1,"generator":"s3g","outputs":["./x.html"]})");
  CHECK_FALSE(readManifest(directory.path()).has_value());
}

TEST_CASE("removeStaleOutputs deletes stale files and prunes empty directories") {
  TestDir directory;
  std::filesystem::create_directories(directory.file("blog"));
  writeTextFile(directory.file("blog/old.html"), "old");
  writeTextFile(directory.file("blog/keep.html"), "keep");
  writeTextFile(directory.file("unknown.txt"), "unknown");

  Manifest previous;
  previous.outputs = {"blog/old.html", "blog/keep.html"};
  Manifest current;
  current.outputs = {"blog/keep.html"};

  REQUIRE(removeStaleOutputs(directory.path(), previous, current).has_value());
  CHECK_FALSE(std::filesystem::exists(directory.file("blog/old.html")));
  CHECK(std::filesystem::exists(directory.file("blog/keep.html")));
  CHECK(std::filesystem::exists(directory.file("unknown.txt")));
  CHECK(std::filesystem::is_directory(directory.file("blog")));

  Manifest onePrevious;
  onePrevious.outputs = {"blog/keep.html"};
  REQUIRE(
      removeStaleOutputs(directory.path(), onePrevious, Manifest{}).has_value());
  CHECK_FALSE(std::filesystem::exists(directory.file("blog/keep.html")));
  CHECK_FALSE(std::filesystem::exists(directory.file("blog")));
  CHECK(std::filesystem::exists(directory.file("unknown.txt")));
}

TEST_CASE("removeStaleOutputs never deletes unknown files") {
  TestDir directory;
  writeTextFile(directory.file("known.html"), "known");
  writeTextFile(directory.file("manual.html"), "manual");

  Manifest previous;
  previous.outputs = {"known.html"};
  REQUIRE(
      removeStaleOutputs(directory.path(), previous, Manifest{}).has_value());
  CHECK_FALSE(std::filesystem::exists(directory.file("known.html")));
  CHECK(std::filesystem::exists(directory.file("manual.html")));
}

TEST_CASE("removeStaleOutputs rejects escaping paths") {
  TestDir parent;
  TestDir output;
  writeTextFile(parent.file("outside.html"), "outside");

  Manifest previous;
  previous.outputs = {output.path().filename().string() + "/../outside.html"};
  const std::expected<void, BuildError> removed =
      removeStaleOutputs(output.path(), previous, Manifest{});
  CHECK_FALSE(removed.has_value());
  CHECK(std::filesystem::exists(parent.file("outside.html")));
}

TEST_CASE("removeStaleOutputs does not follow directory symlinks") {
  TestDir parent;
  TestDir output;
  const std::filesystem::path outside = parent.file("outside");
  std::filesystem::create_directories(outside);
  writeTextFile(outside / "file.html", "outside");

  std::error_code ec;
  std::filesystem::create_directory_symlink(outside, output.file("link"), ec);
  if (ec) {
    return; // Platform does not support symlinks; the lexical guard is tested
            // above.
  }

  Manifest previous;
  previous.outputs = {"link/file.html"};
  const std::expected<void, BuildError> removed =
      removeStaleOutputs(output.path(), previous, Manifest{});
  CHECK_FALSE(removed.has_value());
  CHECK(std::filesystem::exists(outside / "file.html"));
}
