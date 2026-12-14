// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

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
#include <string_view>

using namespace s3g;

#ifndef S3G_SOURCE_DIR
#define S3G_SOURCE_DIR "."
#endif

namespace {

void checkExample(std::string_view name) {
  const std::filesystem::path root =
      std::filesystem::path{S3G_SOURCE_DIR} / "examples" / name;

  const std::expected<SiteConfig, BuildError> site =
      parseConfig((root / "config.yaml").string());
  REQUIRE(site.has_value());

  const std::expected<ScanResult, BuildError> scanned =
      findHtmlFiles(root / "templates");
  REQUIRE(scanned.has_value());

  const std::expected<SnippetSet, BuildError> snippets =
      loadSnippets(scanned->htmlFiles);
  REQUIRE(snippets.has_value());

  const std::expected<std::vector<std::string>, BuildError> staticPaths =
      listStaticFiles(root / "static");
  REQUIRE(staticPaths.has_value());

  const SiteGraph graph{*site};
  const std::expected<AuditReport, BuildError> report =
      runDoctor(*site, *snippets, root / "prose", graph, *staticPaths,
                root / "static");
  REQUIRE(report.has_value());
  CHECK_FALSE(report->hasErrors());
  CHECK_FALSE(report->hasWarnings());
}

} // namespace

TEST_CASE("examples build and audit cleanly") {
  checkExample("handbook");
  checkExample("catalog");
}
