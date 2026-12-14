// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "TestDir.hpp"
#include "app/serve.hpp"
#include <doctest/doctest.h>
#include <filesystem>
#include <string>
#include <string_view>

using namespace s3g;

TEST_CASE("resolveServePath maps safe request paths") {
  TestDir directory;
  const std::filesystem::path root = directory.path();
  writeTextFile(root / "index.html", "index");
  writeTextFile(root / "style.css", "body{}");
  std::filesystem::create_directories(root / "nested");
  writeTextFile(root / "nested" / "page.html", "page");
  writeTextFile(root / "nested" / "index.html", "nested index");

  const std::optional<std::filesystem::path> index =
      resolveServePath(root, "/");
  REQUIRE(index.has_value());
  CHECK(index->filename() == "index.html");

  const std::optional<std::filesystem::path> nestedIndex =
      resolveServePath(root, "/nested/");
  REQUIRE(nestedIndex.has_value());
  CHECK(nestedIndex->filename() == "index.html");
  CHECK(nestedIndex->parent_path().filename() == "nested");

  const std::optional<std::filesystem::path> page =
      resolveServePath(root, "/nested/page.html");
  REQUIRE(page.has_value());
  CHECK(page->filename() == "page.html");

  CHECK_FALSE(resolveServePath(root, "/missing.html").has_value());
  CHECK_FALSE(resolveServePath(root, "/../config.yaml").has_value());
  CHECK_FALSE(resolveServePath(root, "/nested/../../outside").has_value());
  CHECK_FALSE(resolveServePath(root, std::string_view{"bad\0path", 8})
                  .has_value());
}

TEST_CASE("injectReloadScript inserts before the body close") {
  const std::string injected =
      injectReloadScript("<html><body>hello</body></html>", 7);
  CHECK(injected.find("<script src=\"/__s3g/reload.js\"></script>") !=
        std::string::npos);
  CHECK(injected.find("__s3gBuildId = 7") != std::string::npos);
  CHECK(injected.find("</body>") != std::string::npos);
  CHECK(injected.find("</body>") >
        injected.find("__s3g/reload.js"));

  const std::string appended = injectReloadScript("<p>fragment</p>", 7);
  CHECK(appended.starts_with("<p>fragment</p>"));
  CHECK(appended.find("__s3g/reload.js") != std::string::npos);
}

TEST_CASE("formatServeStatusJson encodes overlay status") {
  ServeStatus status;
  status.buildId = 7;
  status.wroteOutput = false;
  status.blocked = true;
  status.errorCount = 1;
  status.warningCount = 2;
  status.pageCount = 3;
  status.pageKindSummary = "3 standalone";
  status.error = "render \"failed\"";
  status.findings = {"error: broken link -> missing.html"};

  const std::string json = formatServeStatusJson(status);
  CHECK(json.find("\"buildId\": 7") != std::string::npos);
  CHECK(json.find("\"wroteOutput\": false") != std::string::npos);
  CHECK(json.find("\"blocked\": true") != std::string::npos);
  CHECK(json.find("\"errorCount\": 1") != std::string::npos);
  CHECK(json.find("\"warningCount\": 2") != std::string::npos);
  CHECK(json.find("render \\\"failed\\\"") != std::string::npos);
  CHECK(json.find("broken link") != std::string::npos);
}
