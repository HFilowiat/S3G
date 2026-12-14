// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "output/plan.hpp"
#include <doctest/doctest.h>
#include <expected>
#include <filesystem>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace s3g;

namespace {

RenderResult renderedPage(std::string path) {
  RenderResult rendered;
  rendered.pages.push_back(
      RenderedPage{.path = std::filesystem::path{std::move(path)}, .html = ""});
  return rendered;
}

} // namespace

TEST_CASE("planOutputs records rendered pages and static files") {
  SiteConfig site;
  const RenderResult rendered = renderedPage("index.html");

  const std::expected<OutputPlan, BuildError> plan =
      planOutputs(site, rendered, {"style.css", "assets/app.js"});
  REQUIRE(plan.has_value());
  CHECK(plan->manifest.outputs ==
        std::set<std::string>{"assets/app.js", "index.html", "style.css"});
  CHECK(plan->staticPaths ==
        std::vector<std::string>{"style.css", "assets/app.js"});
}

TEST_CASE("planOutputs rejects a static file that collides with a page") {
  SiteConfig site;
  const RenderResult rendered = renderedPage("index.html");

  CHECK_FALSE(planOutputs(site, rendered, {"index.html"}).has_value());
}

TEST_CASE("planOutputs rejects the build manifest as a static file") {
  SiteConfig site;
  const RenderResult rendered = renderedPage("index.html");

  CHECK_FALSE(
      planOutputs(site, rendered, {std::string{manifestFileName}}).has_value());
}

TEST_CASE("planOutputs rejects duplicate generated page paths") {
  SiteConfig site;
  RenderResult rendered = renderedPage("index.html");
  rendered.pages.push_back(
      RenderedPage{.path = std::filesystem::path{"index.html"}, .html = ""});

  CHECK_FALSE(planOutputs(site, rendered, {}).has_value());
}
