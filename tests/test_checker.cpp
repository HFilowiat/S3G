// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "TestDir.hpp"
#include "checker.hpp"
#include "site.hpp"
#include <doctest/doctest.h>
#include <filesystem>
#include <set>
#include <vector>

TEST_CASE("checkInternalLinks detects broken nav link") {
  SiteConfig site;
  site.title = "Site";
  site.nav.push_back({"Home", "index.html"});
  site.nav.push_back({"About", "about.html"});

  Page page;
  page.path = "index.html";
  page.title = "Home";
  site.pages.push_back(page);

  std::set<std::string> pagePaths;
  for (const Page &p : site.pages) {
    pagePaths.insert(p.path);
  }
  auto broken = checkInternalLinks(site, pagePaths);
  REQUIRE(broken.size() == 1);
  CHECK(broken[0].sourcePage == "nav");
  CHECK(broken[0].linkTarget == "about.html");
}

TEST_CASE("checkInternalLinks passes on valid nav links") {
  SiteConfig site;
  site.title = "Site";
  site.nav.push_back({"Home", "index.html"});

  Page page;
  page.path = "index.html";
  page.title = "Home";
  site.pages.push_back(page);

  std::set<std::string> pagePaths;
  for (const Page &p : site.pages) {
    pagePaths.insert(p.path);
  }
  CHECK(checkInternalLinks(site, pagePaths).empty());
}

TEST_CASE("checkInternalLinks detects broken element link") {
  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "card";
  element.values["link"] = "missing.html";
  page.elements.push_back(element);

  site.pages.push_back(page);

  std::set<std::string> pagePaths;
  for (const Page &p : site.pages) {
    pagePaths.insert(p.path);
  }
  auto broken = checkInternalLinks(site, pagePaths);
  REQUIRE(broken.size() == 1);
  CHECK(broken[0].sourcePage == "index.html");
  CHECK(broken[0].linkTarget == "missing.html");
}

TEST_CASE("checkInternalLinks ignores external links") {
  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "card";
  element.values["link"] = "https://example.com";
  page.elements.push_back(element);

  site.pages.push_back(page);

  std::set<std::string> pagePaths;
  for (const Page &p : site.pages) {
    pagePaths.insert(p.path);
  }
  CHECK(checkInternalLinks(site, pagePaths).empty());
}

TEST_CASE("checkMetadata warns on missing description and date") {
  SiteConfig site;
  Page page;
  page.path = "index.html";
  site.pages.push_back(page);

  std::vector<MetadataWarning> warnings = checkMetadata(site);
  REQUIRE(warnings.size() == 2);
  CHECK(warnings[0].field == "description");
  CHECK(warnings[1].field == "date");
}

TEST_CASE("checkMetadata passes when metadata present") {
  SiteConfig site;
  Page page;
  page.path = "index.html";
  page.description = "A page";
  page.date = "2026-08-19";
  site.pages.push_back(page);

  CHECK(checkMetadata(site).empty());
}

TEST_CASE("runDoctor collects all issues") {
  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "card";
  element.values["link"] = "missing.html";
  page.elements.push_back(element);

  site.pages.push_back(page);
  site.nav.push_back({"Home", "index.html"});
  site.nav.push_back({"Ghost", "ghost.html"});

  TestDir templatesDir;
  writeTextFile(
      templatesDir.file("page.html"),
      R"(<html><head><title>{{siteTitle}} - {{title}}</title></head><body>{{items}}</body></html>)");
  writeTextFile(templatesDir.file("navbar.html"), R"(<nav>{{items}}</nav>)");
  writeTextFile(templatesDir.file("link.html"),
                R"(<a href="{{href}}">{{text}}</a>)");
  writeTextFile(templatesDir.file("card.html"), R"(<div>{{link}}</div>)");

  std::vector<std::filesystem::path> templates = {
      templatesDir.file("page.html"), templatesDir.file("navbar.html"),
      templatesDir.file("link.html"), templatesDir.file("card.html")};

  TestDir outputDir;
  auto result = runDoctor(site, templates, outputDir.path());
  REQUIRE(result);

  CHECK(result->linkErrorCount > 0);
  CHECK(result->metadataWarningCount > 0);
}
