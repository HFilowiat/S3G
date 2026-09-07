// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "TestDir.hpp"
#include "checker.hpp"
#include "renderer.hpp"
#include "site.hpp"
#include <algorithm>
#include <doctest/doctest.h>
#include <expected>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace s3g;

/// @brief Stand-in prose directory for suites without from: elements; never
/// touched because no element carries a `from` field.
const std::filesystem::path kUnusedProse{"./prose"};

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
  auto broken = checkInternalLinks(site, kUnusedProse, pagePaths);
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
  CHECK(checkInternalLinks(site, kUnusedProse, pagePaths).empty());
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
  auto broken = checkInternalLinks(site, kUnusedProse, pagePaths);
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
  CHECK(checkInternalLinks(site, kUnusedProse, pagePaths).empty());
}

TEST_CASE("checkInternalLinks ignores external nav URLs") {
  SiteConfig site;
  site.title = "Site";
  site.nav.push_back({"Repo", "https://github.com/example/s3g"});
  site.nav.push_back({"Mail", "mailto:hi@example.com"});
  site.nav.push_back({"Section", "#intro"});

  Page page;
  page.path = "index.html";
  page.title = "Home";
  site.pages.push_back(page);

  std::set<std::string> pagePaths;
  for (const Page &p : site.pages) {
    pagePaths.insert(p.path);
  }
  CHECK(checkInternalLinks(site, kUnusedProse, pagePaths).empty());
}

TEST_CASE("checkInternalLinks validates root-absolute targets") {
  SiteConfig site;
  site.title = "Site";
  site.nav.push_back({"Home", "/index.html"});
  site.nav.push_back({"Missing", "/missing.html"});

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "card";
  element.values["link"] = "/also-missing.html";
  page.elements.push_back(element);

  site.pages.push_back(page);

  std::set<std::string> pagePaths;
  for (const Page &p : site.pages) {
    pagePaths.insert(p.path);
  }

  const std::vector<LinkCheckResult> broken =
      checkInternalLinks(site, kUnusedProse, pagePaths);
  REQUIRE(broken.size() == 2);
  CHECK(broken[0].sourcePage == "nav");
  CHECK(broken[0].linkTarget == "/missing.html");
  CHECK(broken[1].linkTarget == "/also-missing.html");
}

TEST_CASE("checkInternalLinks checks nested element values") {
  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element section;
  section.snippet = "section";

  Element goodCard;
  goodCard.snippet = "card";
  goodCard.values["link"] = "index.html";

  Element badCard;
  badCard.snippet = "card";
  badCard.values["link"] = "nested-missing.html";

  section.slots["items"] = {goodCard, badCard};
  page.elements.push_back(section);
  site.pages.push_back(page);

  std::set<std::string> pagePaths;
  for (const Page &p : site.pages) {
    pagePaths.insert(p.path);
  }

  const std::vector<LinkCheckResult> broken =
      checkInternalLinks(site, kUnusedProse, pagePaths);
  REQUIRE(broken.size() == 1);
  CHECK(broken[0].sourcePage == "index.html");
  CHECK(broken[0].linkTarget == "nested-missing.html");
}

TEST_CASE("checkInternalLinks checks slots on pages and the site") {
  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element shellCard;
  shellCard.snippet = "card";
  shellCard.values["link"] = "shell-missing.html";
  page.slots["banner"].push_back(shellCard);

  Element sharedCard;
  sharedCard.snippet = "card";
  sharedCard.values["link"] = "shared-missing.html";
  site.slots["footer"].push_back(sharedCard);

  site.pages.push_back(page);

  std::set<std::string> pagePaths;
  for (const Page &p : site.pages) {
    pagePaths.insert(p.path);
  }

  const std::vector<LinkCheckResult> broken =
      checkInternalLinks(site, kUnusedProse, pagePaths);
  REQUIRE(broken.size() == 2);

  // Both tiers are attributed to the publishing page.
  CHECK(broken[0].sourcePage == "index.html");
  CHECK(broken[0].linkTarget == "shell-missing.html");
  CHECK(broken[1].sourcePage == "index.html");
  CHECK(broken[1].linkTarget == "shared-missing.html");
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

TEST_CASE("checkMetadata warns on non-ISO date") {
  SiteConfig site;
  Page page;
  page.path = "index.html";
  page.description = "A page";
  page.date = "banana";
  site.pages.push_back(page);

  const std::vector<MetadataWarning> warnings = checkMetadata(site);
  REQUIRE(warnings.size() == 1);
  CHECK(warnings[0].field == "date");
  CHECK(warnings[0].message.find("ISO 8601") != std::string::npos);
}

TEST_CASE("checkMetadata rejects impossible calendar dates") {
  SiteConfig site;
  Page page;
  page.path = "index.html";
  page.description = "A page";
  page.date = "2026-02-31"; // well-formed shape, nonexistent day
  site.pages.push_back(page);
  Page leapDay;
  leapDay.path = "other.html";
  leapDay.description = "A page";
  leapDay.date = "2027-02-29"; // not a leap year
  site.pages.push_back(leapDay);

  const std::vector<MetadataWarning> warnings = checkMetadata(site);
  REQUIRE(warnings.size() == 2);
  CHECK(warnings[0].page == "index.html");
  CHECK(warnings[1].page == "other.html");
}

TEST_CASE("checkInternalLinks resolves element links against page directory") {
  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "blog/post.html";
  page.title = "Post";

  Element good;
  good.snippet = "card";
  good.values["link"] = "sibling.html"; // resolves to blog/sibling.html
  good.values["up"] = "../index.html";  // resolves to index.html

  Element bad;
  bad.snippet = "card";
  bad.values["link"] = "missing.html"; // blog/missing.html does not exist

  page.elements.push_back(good);
  page.elements.push_back(bad);
  site.pages.push_back(page);

  Page siblingPage;
  siblingPage.path = "blog/sibling.html";
  siblingPage.title = "Sibling";
  site.pages.push_back(siblingPage);
  Page rootIndex;
  rootIndex.path = "index.html";
  rootIndex.title = "Home";
  site.pages.push_back(rootIndex);

  const std::set<std::string> pagePaths = buildPagePaths(site);

  const std::vector<LinkCheckResult> broken =
      checkInternalLinks(site, kUnusedProse, pagePaths);
  REQUIRE(broken.size() == 1);
  CHECK(broken[0].sourcePage == "blog/post.html");
  CHECK(broken[0].linkTarget == "missing.html");
}

TEST_CASE("checkInternalLinks flags targets escaping the site root") {
  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "card";
  element.values["link"] = "../../escape.html";
  page.elements.push_back(element);

  site.pages.push_back(page);

  const std::set<std::string> pagePaths = buildPagePaths(site);

  const std::vector<LinkCheckResult> broken =
      checkInternalLinks(site, kUnusedProse, pagePaths);
  REQUIRE(broken.size() == 1);
  CHECK(broken[0].linkTarget == "../../escape.html");
}

TEST_CASE("checkInternalLinks checks prose links against embedding page") {
  TestDir proseDir;
  writeTextFile(proseDir.file("nested.md"),
                "[good](sibling.html) [root](/index.html) [bad](ghost.html)");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "blog/post.html";
  page.title = "Post";

  Element element;
  element.snippet = "proseContent";
  element.from = "nested.md";
  page.elements.push_back(element);
  site.pages.push_back(page);

  Page sibling;
  sibling.path = "blog/sibling.html";
  sibling.title = "Sibling";
  site.pages.push_back(sibling);
  Page index;
  index.path = "index.html";
  index.title = "Home";
  site.pages.push_back(index);

  const std::set<std::string> pagePaths = buildPagePaths(site);

  const std::vector<LinkCheckResult> broken =
      checkInternalLinks(site, proseDir.path(), pagePaths);
  REQUIRE(broken.size() == 1);

  CHECK(broken[0].sourcePage == "blog/post.html");
  CHECK(broken[0].linkTarget == "ghost.html");
}

TEST_CASE("checkTemplateSoundness accepts empty lists") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteTitle}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("row.html"),
                "{{ #each rows }}x{{ /each }}");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "row";
  element.lists = std::map<std::string, std::vector<ListEntry>>{{"rows", {}}};
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("row.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  CHECK(checkTemplateSoundness(site, *snippets, proseDir.path()).empty());
}

TEST_CASE("checkTemplateSoundness tracks custom page fields") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteTitle}}|{{title}}|{{date}}|{{description}}|{{byline}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("card.html"), "<div>{{name}}</div>");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";
  page.values["byline"] = "Alice";
  page.values["titel"] = "oops";

  Element element;
  element.snippet = "card";
  element.values["name"] = "Hello";
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  const std::vector<SoundnessWarning> warnings =
      checkTemplateSoundness(site, *snippets, proseDir.path());

  REQUIRE(warnings.size() == 1);
  CHECK_FALSE(warnings[0].missing);
  CHECK(warnings[0].name == "titel");
  CHECK(warnings[0].snippet.empty());
}

TEST_CASE("checkTemplateSoundness warns on unused slot structure") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteTitle}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("card.html"), "<div>{{name}}</div>");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element card;
  card.snippet = "card";
  card.values["name"] = "Hello";

  Element shellCard;
  shellCard.snippet = "card";
  shellCard.values["name"] = "Shell";
  page.slots["banner"].push_back(shellCard);
  page.elements.push_back(card);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  const std::vector<SoundnessWarning> warnings =
      checkTemplateSoundness(site, *snippets, proseDir.path());

  REQUIRE(warnings.size() == 1);
  CHECK_FALSE(warnings[0].missing);
  CHECK(warnings[0].isSlot);
  CHECK(warnings[0].name == "banner");
}

TEST_CASE("checkTemplateSoundness accepts filled and unfilled slots") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteTitle}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}{{slot banner}}");
  writeTextFile(templatesDirectory.file("card.html"), "<div>{{name}}</div>");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element card;
  card.snippet = "card";
  card.values["name"] = "Hello";
  page.elements.push_back(card);

  Element shellCard;
  shellCard.snippet = "card";
  shellCard.values["name"] = "Shell";
  page.slots["banner"].push_back(shellCard);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  CHECK(checkTemplateSoundness(site, *snippets, proseDir.path()).empty());
}

TEST_CASE("runAudit aggregates link, metadata and soundness findings") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteTitle}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("card.html"),
                "<div>{{link}}{{ghostValue}}</div>");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "card";
  element.values["link"] = "missing.html";
  element.values["legacy"] = "unused-setting";
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  TestDir proseDir;
  const AuditReport audit = runAudit(site, *snippets, proseDir.path());

  REQUIRE(audit.brokenLinks.size() == 1);
  CHECK(audit.brokenLinks[0].sourcePage == "index.html");
  CHECK(audit.brokenLinks[0].linkTarget == "missing.html");

  REQUIRE(audit.metadataWarnings.size() == 2);

  REQUIRE(audit.soundnessWarnings.size() == 2);
  CHECK(audit.soundnessWarnings[0].missing);
  CHECK(audit.soundnessWarnings[0].name == "ghostValue");
  CHECK_FALSE(audit.soundnessWarnings[1].missing);
  CHECK(audit.soundnessWarnings[1].name == "legacy");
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
      R"(<html><head><title>{{siteTitle}} - {{title}}</title></head><body>{{slot body}}</body></html>)");
  writeTextFile(templatesDir.file("navbar.html"),
                R"(<nav>{{slot navLinks}}</nav>)");
  writeTextFile(templatesDir.file("link.html"),
                R"(<a href="{{href}}">{{text}}</a>)");
  writeTextFile(templatesDir.file("card.html"), R"(<div>{{link}}</div>)");

  std::vector<std::filesystem::path> templates = {
      templatesDir.file("page.html"), templatesDir.file("navbar.html"),
      templatesDir.file("link.html"), templatesDir.file("card.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  TestDir proseDir;
  const std::expected<DoctorReport, s3g::BuildError> result =
      runDoctor(site, *snippets, proseDir.path());
  REQUIRE(result);

  CHECK(result->linkErrorCount == 2);
  CHECK(result->metadataWarningCount == 2);
}

TEST_CASE("runDoctor counts accessibility severities separately") {
  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";
  page.description = "A page";
  page.date = "2026-08-19";
  site.pages.push_back(page);

  TestDir templatesDir;
  writeTextFile(
      templatesDir.file("page.html"),
      R"(<html lang="en"><head></head><body><a href="x"></a>{{slot body}}</body></html>)");
  writeTextFile(templatesDir.file("navbar.html"),
                R"(<nav>{{slot navLinks}}</nav>)");
  writeTextFile(templatesDir.file("link.html"),
                R"(<a href="{{href}}">{{text}}</a>)");

  const std::vector<std::filesystem::path> templates = {
      templatesDir.file("page.html"), templatesDir.file("navbar.html"),
      templatesDir.file("link.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  TestDir proseDir;
  const std::expected<DoctorReport, s3g::BuildError> result =
      runDoctor(site, *snippets, proseDir.path());
  REQUIRE(result);

  CHECK(result->accessibilityErrorCount == 1);
  CHECK(result->accessibilityWarningCount == 1);
}

TEST_CASE("runDoctor reports unreferenced config values via soundness") {
  SiteConfig site;
  site.title = "Site";
  site.jsonLd = true;

  Page page;
  page.path = "index.html";
  page.title = "Home";
  site.pages.push_back(page);

  TestDir templatesDir;
  writeTextFile(
      templatesDir.file("page.html"),
      R"(<html lang="en"><head><title>{{title}}</title></head><body>{{slot body}}</body></html>)");

  const auto snippets = loadSnippets({templatesDir.file("page.html")});
  REQUIRE(snippets.has_value());

  TestDir proseDir;
  const std::expected<DoctorReport, s3g::BuildError> result =
      runDoctor(site, *snippets, proseDir.path());
  REQUIRE(result);

  CHECK(result->accessibilityIssues.empty());
  CHECK(result->audit.soundnessWarnings.size() >= 1);

  const auto it = std::find_if(
      result->audit.soundnessWarnings.begin(),
      result->audit.soundnessWarnings.end(),
      [](const SoundnessWarning &warning) { return warning.name == "jsonLd"; });
  REQUIRE(it != result->audit.soundnessWarnings.end());
  CHECK_FALSE(it->missing);
  CHECK(it->snippet.empty());
  CHECK(it->hint.find("{{jsonLd}}") != std::string::npos);
}

TEST_CASE("runDoctor fails with the render error on broken sites") {
  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  Element element;
  element.snippet = "ghost";
  page.elements.push_back(element);
  site.pages.push_back(page);

  TestDir templatesDir;
  writeTextFile(templatesDir.file("page.html"),
                R"(<html><body>{{slot body}}</body></html>)");

  const auto snippets = loadSnippets({templatesDir.file("page.html")});
  REQUIRE(snippets.has_value());

  TestDir proseDir;
  const std::expected<DoctorReport, s3g::BuildError> result =
      runDoctor(site, *snippets, proseDir.path());

  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().formatted().find("render failed") != std::string::npos);
  CHECK(result.error().formatted().find("unknown snippet") != std::string::npos);
}

TEST_CASE("runDoctor audits without writing any files") {
  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";
  page.description = "A page";
  page.date = "2026-08-19";
  site.pages.push_back(page);

  TestDir templatesDir;
  writeTextFile(
      templatesDir.file("page.html"),
      R"(<html lang="en"><head><title>{{siteTitle}} - {{title}}</title></head><body>{{slot body}}</body></html>)");
  writeTextFile(templatesDir.file("navbar.html"),
                R"(<nav>{{slot navLinks}}</nav>)");
  writeTextFile(templatesDir.file("link.html"),
                R"(<a href="{{href}}">{{text}}</a>)");

  const auto snippets = loadSnippets({templatesDir.file("page.html"),
                                      templatesDir.file("navbar.html"),
                                      templatesDir.file("link.html")});
  REQUIRE(snippets.has_value());

  TestDir workDir;
  const std::filesystem::path proseDir = workDir.file("prose");
  std::filesystem::create_directories(proseDir);

  const std::expected<DoctorReport, s3g::BuildError> result =
      runDoctor(site, *snippets, proseDir);
  REQUIRE(result);

  size_t entries = 0;
  bool onlyProse = true;
  for (const std::filesystem::directory_entry &entry :
       std::filesystem::directory_iterator(workDir.path())) {
    ++entries;
    if (entry.path().filename() != "prose" ||
        !std::filesystem::is_empty(entry.path())) {
      onlyProse = false;
    }
  }
  CHECK(entries == 1);
  CHECK(onlyProse);
}

TEST_CASE("checkTemplateSoundness locates missing references") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteTitle}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("card.html"), "<div>{{ titel }}</div>");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "card";
  element.values["link"] = "index.html";
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  const std::vector<SoundnessWarning> warnings =
      checkTemplateSoundness(site, *snippets, proseDir.path());

  REQUIRE(warnings.size() == 2);

  CHECK(warnings[0].missing == true);
  CHECK(warnings[0].name == "titel");
  CHECK(warnings[0].snippet == "card");
  CHECK(warnings[0].line == 1);
  CHECK(warnings[0].column == 6); // is at the "{{"

  CHECK(warnings[1].missing == false);
  CHECK(warnings[1].name == "link");
  CHECK(warnings[1].snippet.empty());
}

TEST_CASE("checkTemplateSoundness accepts fully wired lists") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteTitle}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("row.html"),
                "{{ #each rows }}{{ label }}{{ /each }}");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "row";
  element.lists = std::map<std::string, std::vector<ListEntry>>{
      {"rows", {ListEntry{"", {{"label", "A"}}}}}};
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("row.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  CHECK(checkTemplateSoundness(site, *snippets, proseDir.path()).empty());
}

TEST_CASE("checkTemplateSoundness flags dead config values") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteTitle}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "hero";
  element.values["legacy"] = "unused-setting";
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  const std::vector<SoundnessWarning> warnings =
      checkTemplateSoundness(site, *snippets, proseDir.path());

  REQUIRE(warnings.size() == 1);
  CHECK(warnings[0].missing == false);
  CHECK(warnings[0].name == "legacy");
  CHECK(warnings[0].snippet.empty());
  CHECK(warnings[0].line == 0);
}

TEST_CASE("checkTemplateSoundness sibling value does not satisfy sibling frame") {
  TestDir templatesDirectory;
  TestDir proseDir;
  // `via` is provided only on the second card; the first card must not see it
  // even though the old scope-insensitive pass would have.
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteTitle}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}{{slot banner}}");
  writeTextFile(templatesDirectory.file("card.html"), "<div>{{ via }}</div>");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element firstCard;
  firstCard.snippet = "card";
  page.elements.push_back(firstCard);

  Element secondCard;
  secondCard.snippet = "card";
  secondCard.values["via"] = "V";
  page.slots["banner"].push_back(secondCard);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  const std::vector<SoundnessWarning> warnings =
      checkTemplateSoundness(site, *snippets, proseDir.path());

  REQUIRE(warnings.size() == 1);
  CHECK(warnings[0].missing == true);
  CHECK(warnings[0].name == "via");
  CHECK(warnings[0].snippet == "card");
  CHECK(warnings[0].hint == "in 'index.html'");
  // The first (unfilled) card is the reported scope; secondCard's value is not
  // visible because it lives on a sibling frame.
  CHECK(warnings[0].column == 6);
}

TEST_CASE("checkTemplateSoundness ancestor value satisfies nested frame") {
  TestDir templatesDirectory;
  TestDir proseDir;
  // The shell provides `accent`; the card nested inside its slot must resolve
  // it against the ancestor frame (exact scope chain), not report it missing.
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteTitle}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("shell.html"),
                "<nav>{{ accent }}{{ slot content }}</nav>");
  writeTextFile(templatesDirectory.file("card.html"), "<div>{{ accent }}</div>");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element shell;
  shell.snippet = "shell";
  shell.values["accent"] = "blue";
  Element card;
  card.snippet = "card";
  shell.slots["content"].push_back(card);
  page.elements.push_back(shell);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("shell.html"),
      templatesDirectory.file("card.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  CHECK(checkTemplateSoundness(site, *snippets, proseDir.path()).empty());
}

TEST_CASE("checkTemplateSoundness checks references inside a truthy when") {
  TestDir templatesDirectory;
  TestDir proseDir;
  // The when-branch renders (description is truthy) so the reference it
  // contains must be resolved; 'titel' is a typo and must be reported.
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteTitle}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("card.html"),
                "<div>{{#when description}}<p>{{ titel }}</p>{{/when}}</div>");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "card";
  element.values["description"] = "Visible";
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  const std::vector<SoundnessWarning> warnings =
      checkTemplateSoundness(site, *snippets, proseDir.path());

  REQUIRE(warnings.size() == 1);
  CHECK(warnings[0].missing);
  CHECK(warnings[0].name == "titel");
  CHECK(warnings[0].snippet == "card");
  CHECK(warnings[0].line == 1);
  CHECK(warnings[0].column == 30);
  CHECK(warnings[0].hint == "in 'index.html'");
}

TEST_CASE("checkTemplateSoundness accepts provided values in truthy when") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteTitle}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("card.html"),
                "<div>{{#when description}}<p>{{ description }}</p>"
                "{{/when}}</div>");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "card";
  element.values["description"] = "Visible";
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  CHECK(checkTemplateSoundness(site, *snippets, proseDir.path()).empty());
}

TEST_CASE("checkTemplateSoundness ignores references inside a falsy when") {
  TestDir templatesDirectory;
  TestDir proseDir;
  // 'description' is "" so the branch never renders; its contents are an
  // intentional dead zone and must not produce findings.
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteTitle}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("card.html"),
                "<div>{{#when description}}<p>{{ titel }}</p>{{/when}}</div>");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "card";
  element.values["description"] = "";
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  CHECK(checkTemplateSoundness(site, *snippets, proseDir.path()).empty());
}

TEST_CASE("checkTemplateSoundness checks when children only for non-empty lists") {
  TestDir templatesDirectory;
  TestDir proseDir;
  // Rendered (list non-empty): children checked, so the typo is caught.
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteTitle}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("shell.html"),
                "{{#when tags}}<p>{{ tag }}</p>{{/when}}");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "shell";
  element.lists = std::map<std::string, std::vector<ListEntry>>{
      {"tags", {ListEntry{"", {{"tag", "cpp"}}}}}};
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("shell.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  const std::vector<SoundnessWarning> warnings =
      checkTemplateSoundness(site, *snippets, proseDir.path());

  REQUIRE(warnings.size() == 1);
  CHECK(warnings[0].missing);
  CHECK(warnings[0].name == "tag");
  CHECK(warnings[0].snippet == "shell");
}

TEST_CASE("checkTemplateSoundness skips when children for empty lists") {
  TestDir templatesDirectory;
  TestDir proseDir;
  // The when-list is empty so nothing renders; references stay unchecked.
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteTitle}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("shell.html"),
                "{{#when tags}}<p>{{ tag }}</p>{{/when}}");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "shell";
  element.lists = std::map<std::string, std::vector<ListEntry>>{{"tags", {}}};
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("shell.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  CHECK(checkTemplateSoundness(site, *snippets, proseDir.path()).empty());
}

TEST_CASE("framed runAudit matches self-built soundness") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteTitle}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("card.html"),
                "<div>{{ hasItem }}{{ ghostItem }}</div>");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "card";
  element.values["hasItem"] = "kept";
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html")};

  const auto snippets = loadSnippets(templates);
  REQUIRE(snippets.has_value());

  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(site, proseDir.path());
  REQUIRE(frames.has_value());

  const AuditReport framed =
      runAudit(site, *snippets, proseDir.path(), &*frames);
  const AuditReport selfBuilt =
      runAudit(site, *snippets, proseDir.path());

  REQUIRE(framed.soundnessWarnings.size() == 1);
  CHECK(framed.soundnessWarnings[0].name == "ghostItem");
  REQUIRE(framed.soundnessWarnings.size() == selfBuilt.soundnessWarnings.size());
  for (size_t index = 0; index < framed.soundnessWarnings.size(); ++index) {
    const SoundnessWarning &a = framed.soundnessWarnings[index];
    const SoundnessWarning &b = selfBuilt.soundnessWarnings[index];
    CHECK(a.snippet == b.snippet);
    CHECK(a.line == b.line);
    CHECK(a.column == b.column);
    CHECK(a.name == b.name);
    CHECK(a.missing == b.missing);
    CHECK(a.isSlot == b.isSlot);
    CHECK(a.hint == b.hint);
  }
  REQUIRE(framed.brokenLinks.size() == selfBuilt.brokenLinks.size());
  for (size_t index = 0; index < framed.brokenLinks.size(); ++index) {
    CHECK(framed.brokenLinks[index].sourcePage ==
          selfBuilt.brokenLinks[index].sourcePage);
    CHECK(framed.brokenLinks[index].linkTarget ==
          selfBuilt.brokenLinks[index].linkTarget);
  }
}
