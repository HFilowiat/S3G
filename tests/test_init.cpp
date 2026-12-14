// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "TestDir.hpp"
#include "app/init.hpp"
#include "audit/checker.hpp"
#include "config/graph.hpp"
#include "config/yaml.hpp"
#include "render/renderer.hpp"
#include "render/scanner.hpp"
#include "output/static.hpp"
#include <doctest/doctest.h>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

using namespace s3g;

TEST_CASE("createStarterSite writes a buildable site") {
  TestDir root;
  const std::filesystem::path siteDirectory = root.file("starter");

  const std::expected<std::vector<std::filesystem::path>, BuildError> created =
      createStarterSite(siteDirectory, false);
  REQUIRE(created.has_value());
  CHECK(std::filesystem::exists(siteDirectory / "config.yaml"));
  CHECK(std::filesystem::exists(siteDirectory / "templates/page.html"));
  CHECK(std::filesystem::exists(siteDirectory / "prose/index.md"));
  CHECK(std::filesystem::exists(siteDirectory / "static/style.css"));

  const std::expected<SiteConfig, BuildError> site =
      parseConfig((siteDirectory / "config.yaml").string());
  REQUIRE(site.has_value());
  CHECK(site->pages.size() == 2);

  const std::expected<ScanResult, BuildError> scanned =
      findHtmlFiles(siteDirectory / "templates");
  REQUIRE(scanned.has_value());
  const std::expected<SnippetSet, BuildError> snippets =
      loadSnippets(scanned->htmlFiles);
  REQUIRE(snippets.has_value());

  const std::expected<std::vector<std::string>, BuildError> staticPaths =
      listStaticFiles(siteDirectory / "static");
  REQUIRE(staticPaths.has_value());

  const SiteGraph graph{*site};
  const std::expected<AuditReport, BuildError> report =
      runDoctor(*site, *snippets, siteDirectory / "prose", graph,
                *staticPaths, siteDirectory / "static");
  REQUIRE(report.has_value());
  CHECK_FALSE(report->hasErrors());
  CHECK_FALSE(report->hasWarnings());

  const std::expected<std::vector<std::filesystem::path>, BuildError> again =
      createStarterSite(siteDirectory, false);
  REQUIRE_FALSE(again.has_value());
  CHECK(again.error().formatted().find("refusing to overwrite") !=
        std::string::npos);

  CHECK(createStarterSite(siteDirectory, true).has_value());
}
