// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "TestDir.hpp"
#include "audit/checker.hpp"
#include "config/content.hpp"
#include "render/renderer.hpp"
#include "output/static.hpp"
#include "config/site.hpp"
#include <algorithm>
#include <doctest/doctest.h>
#include <expected>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace s3g;

// Never touched because no element carries a `from` field.
const std::filesystem::path kUnusedProse{"./prose"};

SnippetSet requireSnippets(const std::vector<std::filesystem::path> &paths) {
  const std::expected<SnippetSet, BuildError> snippets = loadSnippets(paths);
  REQUIRE(snippets.has_value());
  return *snippets;
}

SiteConfig makeSite() {
  SiteConfig site;
  site.title = "Site";
  return site;
}

Page makePage(std::string path, std::string title = "Home") {
  Page page;
  page.path = std::move(path);
  page.title = std::move(title);
  return page;
}

Element makeElement(std::string snippet) {
  Element element;
  element.snippet = std::move(snippet);
  return element;
}

std::set<std::string> normalizedPagePaths(const SiteConfig &site) {
  return SiteGraph{site}.pagePaths();
}

std::vector<SoundnessWarning>
requireSoundness(const SiteConfig &site, const SnippetSet &snippets,
                 const std::filesystem::path &proseDir) {
  const std::expected<std::vector<SoundnessWarning>, BuildError> warnings =
      checkTemplateSoundness(site, snippets, proseDir);
  REQUIRE(warnings.has_value());
  return *warnings;
}

TEST_CASE("checkInternalLinks detects broken nav link") {
  SiteConfig site = makeSite();
  site.nav.push_back({"Home", "index.html"});
  site.nav.push_back({"About", "about.html"});

  Page page = makePage("index.html", "Home");
  site.pages.push_back(page);

  const std::set<std::string> pagePaths = normalizedPagePaths(site);
  auto broken = checkInternalLinks(site, kUnusedProse, pagePaths);
  REQUIRE(broken.size() == 1);
  CHECK(broken[0].sourcePage == "nav");
  CHECK(broken[0].linkTarget == "about.html");
}

TEST_CASE("checkInternalLinks passes on valid nav links") {
  SiteConfig site = makeSite();
  site.nav.push_back({"Home", "index.html"});

  Page page = makePage("index.html", "Home");
  site.pages.push_back(page);

  const std::set<std::string> pagePaths = normalizedPagePaths(site);
  CHECK(checkInternalLinks(site, kUnusedProse, pagePaths).empty());
}

TEST_CASE("checkInternalLinks ignores query strings and fragments") {
  SiteConfig site = makeSite();
  site.nav.push_back({"About", "about.html?from=nav#team"});

  Page about = makePage("about.html", "About");
  site.pages.push_back(about);

  CHECK(checkInternalLinks(site, kUnusedProse, normalizedPagePaths(site))
            .empty());
}

TEST_CASE("checkInternalLinks suggests root-relative fallback") {
  SiteConfig site = makeSite();

  Page nested = makePage("blog/post.html", "Post");
  Element element = makeElement("card");
  element.values["link"] = "index.html";
  nested.elements.push_back(element);
  site.pages.push_back(nested);
  site.pages.push_back(makePage("index.html", "Home"));

  const std::vector<LinkCheckResult> broken =
      checkInternalLinks(site, kUnusedProse, normalizedPagePaths(site));
  REQUIRE(broken.size() == 1);
  CHECK(broken[0].hint.find("{{rootPrefix}}index.html") != std::string::npos);
  CHECK(broken[0].hint.find("{{url}}") != std::string::npos);
}

TEST_CASE("checkInternalLinks suggests the nearest filename") {
  SiteConfig site = makeSite();
  site.nav.push_back({"About", "abuot.html"});
  site.pages.push_back(makePage("about.html", "About"));

  const std::vector<LinkCheckResult> broken =
      checkInternalLinks(site, kUnusedProse, normalizedPagePaths(site));
  REQUIRE(broken.size() == 1);
  CHECK(broken[0].hint.find("did you mean 'about.html'") != std::string::npos);
}

TEST_CASE("checkInternalLinks detects broken element link") {
  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

  Element element = makeElement("card");
  element.values["link"] = "missing.html";
  page.elements.push_back(element);

  site.pages.push_back(page);

  const std::set<std::string> pagePaths = normalizedPagePaths(site);
  auto broken = checkInternalLinks(site, kUnusedProse, pagePaths);
  REQUIRE(broken.size() == 1);
  CHECK(broken[0].sourcePage == "index.html");
  CHECK(broken[0].linkTarget == "missing.html");
}

TEST_CASE("checkInternalLinks ignores external links") {
  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

  Element element = makeElement("card");
  element.values["link"] = "https://example.com";
  page.elements.push_back(element);

  site.pages.push_back(page);

  const std::set<std::string> pagePaths = normalizedPagePaths(site);
  CHECK(checkInternalLinks(site, kUnusedProse, pagePaths).empty());
}

TEST_CASE("checkInternalLinks ignores external nav URLs") {
  SiteConfig site = makeSite();
  site.nav.push_back({"Repo", "https://github.com/example/s3g"});
  site.nav.push_back({"Mail", "mailto:hi@example.com"});
  site.nav.push_back({"Section", "#intro"});

  Page page = makePage("index.html", "Home");
  site.pages.push_back(page);

  const std::set<std::string> pagePaths = normalizedPagePaths(site);
  CHECK(checkInternalLinks(site, kUnusedProse, pagePaths).empty());
}

TEST_CASE("checkInternalLinks validates root-absolute targets") {
  SiteConfig site = makeSite();
  site.nav.push_back({"Home", "/index.html"});
  site.nav.push_back({"Missing", "/missing.html"});

  Page page = makePage("index.html", "Home");

  Element element = makeElement("card");
  element.values["link"] = "/also-missing.html";
  page.elements.push_back(element);

  site.pages.push_back(page);

  const std::set<std::string> pagePaths = normalizedPagePaths(site);

  const std::vector<LinkCheckResult> broken =
      checkInternalLinks(site, kUnusedProse, pagePaths);
  REQUIRE(broken.size() == 2);
  CHECK(broken[0].sourcePage == "nav");
  CHECK(broken[0].linkTarget == "/missing.html");
  CHECK(broken[1].linkTarget == "/also-missing.html");
}

TEST_CASE("checkInternalLinks checks nested element values") {
  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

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

  const std::set<std::string> pagePaths = normalizedPagePaths(site);

  const std::vector<LinkCheckResult> broken =
      checkInternalLinks(site, kUnusedProse, pagePaths);
  REQUIRE(broken.size() == 1);
  CHECK(broken[0].sourcePage == "index.html");
  CHECK(broken[0].linkTarget == "nested-missing.html");
}

TEST_CASE("checkInternalLinks checks slots on pages and the site") {
  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

  Element shellCard;
  shellCard.snippet = "card";
  shellCard.values["link"] = "shell-missing.html";
  page.slots["banner"].push_back(shellCard);

  Element sharedCard;
  sharedCard.snippet = "card";
  sharedCard.values["link"] = "shared-missing.html";
  site.slots["footer"].push_back(sharedCard);

  site.pages.push_back(page);

  const std::set<std::string> pagePaths = normalizedPagePaths(site);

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
  CHECK(warnings[0].severity == Severity::Warning);
  CHECK(warnings[0].hint.find("description") != std::string::npos);
  CHECK(warnings[1].field == "date");
  CHECK(warnings[1].severity == Severity::Warning);
  CHECK(warnings[1].hint.find("date") != std::string::npos);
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
  CHECK(warnings[0].severity == Severity::Error);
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
  CHECK(warnings[0].severity == Severity::Error);
  CHECK(warnings[1].page == "other.html");
  CHECK(warnings[1].severity == Severity::Error);
}

TEST_CASE("checkInternalLinks resolves element links against page directory") {
  SiteConfig site = makeSite();

  Page page = makePage("blog/post.html", "Post");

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

  const std::set<std::string> pagePaths = normalizedPagePaths(site);

  const std::vector<LinkCheckResult> broken =
      checkInternalLinks(site, kUnusedProse, pagePaths);
  REQUIRE(broken.size() == 1);
  CHECK(broken[0].sourcePage == "blog/post.html");
  CHECK(broken[0].linkTarget == "missing.html");
}

TEST_CASE("checkInternalLinks flags targets escaping the site root") {
  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

  Element element = makeElement("card");
  element.values["link"] = "../../escape.html";
  page.elements.push_back(element);

  site.pages.push_back(page);

  const std::set<std::string> pagePaths = normalizedPagePaths(site);

  const std::vector<LinkCheckResult> broken =
      checkInternalLinks(site, kUnusedProse, pagePaths);
  REQUIRE(broken.size() == 1);
  CHECK(broken[0].linkTarget == "../../escape.html");
}

TEST_CASE("checkInternalLinks checks prose links against embedding page") {
  TestDir proseDir;
  writeTextFile(proseDir.file("nested.md"),
                "[good](sibling.html) [root](/index.html) [bad](ghost.html)");

  SiteConfig site = makeSite();

  Page page = makePage("blog/post.html", "Post");

  Element element = makeElement("proseContent");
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

  const std::set<std::string> pagePaths = normalizedPagePaths(site);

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
                "{{siteName}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("row.html"),
                "{{ #each rows }}x{{ /each }}");

  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

  Element element = makeElement("row");
  element.lists = std::map<std::string, std::vector<ListEntry>>{{"rows", {}}};
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("row.html")};

  const SnippetSet snippets = requireSnippets(templates);

  CHECK(requireSoundness(site, snippets, proseDir.path()).empty());
}

TEST_CASE("checkTemplateSoundness tracks custom page fields") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteName}}|{{title}}|{{date}}|{{description}}|{{byline}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("card.html"), "<div>{{name}}</div>");

  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");
  page.values["byline"] = "Alice";
  page.values["titel"] = "oops";

  Element element = makeElement("card");
  element.values["name"] = "Hello";
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html")};

  const SnippetSet snippets = requireSnippets(templates);

  const std::vector<SoundnessWarning> warnings =
      requireSoundness(site, snippets, proseDir.path());

  REQUIRE(warnings.size() == 1);
  CHECK_FALSE(warnings[0].missing);
  CHECK(warnings[0].name == "titel");
  CHECK(warnings[0].snippet.empty());
}

TEST_CASE("checkTemplateSoundness warns on unused slot structure") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteName}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("card.html"), "<div>{{name}}</div>");

  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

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

  const SnippetSet snippets = requireSnippets(templates);

  const std::vector<SoundnessWarning> warnings =
      requireSoundness(site, snippets, proseDir.path());

  REQUIRE(warnings.size() == 1);
  CHECK_FALSE(warnings[0].missing);
  CHECK(warnings[0].isSlot);
  CHECK(warnings[0].name == "banner");
}

TEST_CASE("checkTemplateSoundness accepts filled and unfilled slots") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteName}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}{{slot banner}}");
  writeTextFile(templatesDirectory.file("card.html"), "<div>{{name}}</div>");

  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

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

  const SnippetSet snippets = requireSnippets(templates);

  CHECK(requireSoundness(site, snippets, proseDir.path()).empty());
}

TEST_CASE("checkTemplateSoundness classifies missing references") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{missingDirect}}|{{#when missingOptional}}x{{/when}}"
                "{{slot body}}");

  SiteConfig site = makeSite();
  Page page = makePage("index.html", "Home");
  site.pages.push_back(page);

  const SnippetSet snippets =
      requireSnippets({templatesDirectory.file("page.html")});

  const std::vector<SoundnessWarning> warnings =
      requireSoundness(site, snippets, proseDir.path());

  REQUIRE(warnings.size() == 2);
  CHECK(warnings[0].name == "missingDirect");
  CHECK(warnings[0].severity == Severity::Error);
  CHECK(warnings[1].name == "missingOptional");
  CHECK(warnings[1].severity == Severity::Warning);
}

TEST_CASE("checkTemplateSoundness ignores unused generated values") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{title}}{{slot body}}");

  SiteConfig site = makeSite();
  Page page = makePage("index.html", "Home");
  site.pages.push_back(page);

  const SnippetSet snippets =
      requireSnippets({templatesDirectory.file("page.html")});

  CHECK(requireSoundness(site, snippets, proseDir.path()).empty());
}

TEST_CASE("runAudit aggregates link, metadata and soundness findings") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteName}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("card.html"),
                "<div>{{link}}{{ghostValue}}</div>");

  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

  Element element = makeElement("card");
  element.values["link"] = "missing.html";
  element.values["legacy"] = "unused-setting";
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html")};

  const SnippetSet snippets = requireSnippets(templates);

  TestDir proseDir;
  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(site, proseDir.path());
  REQUIRE(frames.has_value());
  const std::expected<RenderResult, BuildError> rendered =
      renderSite(site, snippets, *frames);
  REQUIRE(rendered.has_value());
  const AuditReport audit =
      runAudit(site, snippets, proseDir.path(), rendered->events,
               SiteGraph{site});

  REQUIRE(audit.brokenLinks.size() == 1);
  CHECK(audit.brokenLinks[0].sourcePage == "index.html");
  CHECK(audit.brokenLinks[0].linkTarget == "missing.html");

  REQUIRE(audit.metadataWarnings.size() == 2);

  REQUIRE(audit.soundnessWarnings.size() == 2);
  CHECK(audit.soundnessWarnings[0].missing);
  CHECK(audit.soundnessWarnings[0].severity == Severity::Error);
  CHECK(audit.soundnessWarnings[0].name == "ghostValue");
  CHECK_FALSE(audit.soundnessWarnings[1].missing);
  CHECK(audit.soundnessWarnings[1].severity == Severity::Warning);
  CHECK(audit.soundnessWarnings[1].name == "legacy");

  CHECK(audit.errorCount() == 2);
  CHECK(audit.warningCount() == 3);
  CHECK(audit.hasErrors());
  CHECK(audit.hasWarnings());
}

TEST_CASE("runDoctor collects all issues") {
  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

  Element element = makeElement("card");
  element.values["link"] = "missing.html";
  page.elements.push_back(element);

  site.pages.push_back(page);
  site.nav.push_back({"Home", "index.html"});
  site.nav.push_back({"Ghost", "ghost.html"});

  TestDir templatesDir;
  writeTextFile(
      templatesDir.file("page.html"),
      R"(<html><head><title>{{siteName}} - {{title}}</title></head><body>{{slot body}}</body></html>)");
  writeTextFile(templatesDir.file("card.html"), R"(<div>{{link}}</div>)");

  std::vector<std::filesystem::path> templates = {
      templatesDir.file("page.html"), templatesDir.file("card.html")};

  const SnippetSet snippets = requireSnippets(templates);

  TestDir proseDir;
  const std::expected<AuditReport, s3g::BuildError> result =
      runDoctor(site, snippets, proseDir.path(), SiteGraph{site});
  REQUIRE(result);

  CHECK(result->brokenLinks.size() == 2);
  CHECK(result->metadataWarnings.size() == 2);
  CHECK(result->errorCount() == 2);
  CHECK(result->warningCount() == 3);
  CHECK(result->hasErrors());
  CHECK(result->hasWarnings());
}

TEST_CASE("runDoctor reports unreferenced config values via soundness") {
  SiteConfig site = makeSite();
  site.jsonLd = true;

  Page page = makePage("index.html", "Home");
  site.pages.push_back(page);

  TestDir templatesDir;
  writeTextFile(
      templatesDir.file("page.html"),
      R"(<html lang="en"><head><title>{{title}}</title></head><body>{{slot body}}</body></html>)");

  const SnippetSet snippets = requireSnippets({templatesDir.file("page.html")});

  TestDir proseDir;
  const std::expected<AuditReport, s3g::BuildError> result =
      runDoctor(site, snippets, proseDir.path(), SiteGraph{site});
  REQUIRE(result);

  CHECK(result->soundnessWarnings.size() >= 1);

  const auto it = std::find_if(
      result->soundnessWarnings.begin(),
      result->soundnessWarnings.end(),
      [](const SoundnessWarning &warning) { return warning.name == "jsonLd"; });
  REQUIRE(it != result->soundnessWarnings.end());
  CHECK_FALSE(it->missing);
  CHECK(it->severity == Severity::Warning);
  CHECK(it->snippet.empty());
  CHECK(it->hint.find("{{jsonLd}}") != std::string::npos);
}

TEST_CASE("runDoctor fails with the render error on broken sites") {
  SiteConfig site = makeSite();

  Page page;
  page.path = "index.html";
  Element element = makeElement("ghost");
  page.elements.push_back(element);
  site.pages.push_back(page);

  TestDir templatesDir;
  writeTextFile(templatesDir.file("page.html"),
                R"(<html><body>{{slot body}}</body></html>)");

  const SnippetSet snippets = requireSnippets({templatesDir.file("page.html")});

  TestDir proseDir;
  const std::expected<AuditReport, s3g::BuildError> result =
      runDoctor(site, snippets, proseDir.path(), SiteGraph{site});

  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().formatted().find("render failed") != std::string::npos);
  CHECK(result.error().formatted().find("unknown snippet") != std::string::npos);
}

TEST_CASE("runDoctor audits without writing any files") {
  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");
  page.description = "A page";
  page.date = "2026-08-19";
  site.pages.push_back(page);

  TestDir templatesDir;
  writeTextFile(
      templatesDir.file("page.html"),
      R"(<html lang="en"><head><title>{{siteName}} - {{title}}</title></head><body>{{slot body}}</body></html>)");

  const SnippetSet snippets = requireSnippets({templatesDir.file("page.html")});

  TestDir workDir;
  const std::filesystem::path proseDir = workDir.file("prose");
  std::filesystem::create_directories(proseDir);

  const std::expected<AuditReport, s3g::BuildError> result =
      runDoctor(site, snippets, proseDir, SiteGraph{site});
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
                "{{siteName}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("card.html"), "<div>{{ titel }}</div>");

  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

  Element element = makeElement("card");
  element.values["link"] = "index.html";
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html")};

  const SnippetSet snippets = requireSnippets(templates);

  const std::vector<SoundnessWarning> warnings =
      requireSoundness(site, snippets, proseDir.path());

  REQUIRE(warnings.size() == 2);

  CHECK(warnings[0].missing == true);
  CHECK(warnings[0].severity == Severity::Error);
  CHECK(warnings[0].name == "titel");
  CHECK(warnings[0].snippet == "card");
  CHECK(warnings[0].line == 1);
  CHECK(warnings[0].column == 6); // is at the "{{"

  CHECK(warnings[1].missing == false);
  CHECK(warnings[1].severity == Severity::Warning);
  CHECK(warnings[1].name == "link");
  CHECK(warnings[1].snippet.empty());
}

TEST_CASE("checkTemplateSoundness accepts fully wired lists") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteName}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("row.html"),
                "{{ #each rows }}{{ label }}{{ /each }}");

  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

  Element element = makeElement("row");
  element.lists = std::map<std::string, std::vector<ListEntry>>{
      {"rows", {ListEntry{"", {{"label", "A"}}}}}};
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("row.html")};

  const SnippetSet snippets = requireSnippets(templates);

  CHECK(requireSoundness(site, snippets, proseDir.path()).empty());
}

TEST_CASE("checkTemplateSoundness flags dead config values") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteName}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("hero.html"), "<div>hero</div>");

  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

  Element element = makeElement("hero");
  element.values["legacy"] = "unused-setting";
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("hero.html")};

  const SnippetSet snippets = requireSnippets(templates);

  const std::vector<SoundnessWarning> warnings =
      requireSoundness(site, snippets, proseDir.path());

  REQUIRE(warnings.size() == 1);
  CHECK(warnings[0].missing == false);
  CHECK(warnings[0].name == "legacy");
  CHECK(warnings[0].snippet.empty());
  CHECK(warnings[0].line == 0);
}

TEST_CASE("checkTemplateSoundness accepts a used nav list and flags an unused one") {
  {
    TestDir templatesDirectory;
    TestDir proseDir;
    writeTextFile(templatesDirectory.file("page.html"),
                  "{{siteName}}|{{title}}|{{date}}|{{description}}"
                  "<nav>{{#each nav}}<a href=\"{{href}}\">{{text}}</a>"
                  "{{/each}}</nav>{{slot body}}");

    SiteConfig site;
    site.title = "Site";
    site.nav.push_back({"Home", "index.html"});

    Page page;
    page.path = "index.html";
    page.title = "Home";
    site.pages.push_back(page);

    const SnippetSet snippets = requireSnippets({templatesDirectory.file("page.html")});

    const std::vector<SoundnessWarning> warnings =
        requireSoundness(site, snippets, proseDir.path());

    CHECK(warnings.empty());
  }

  {
    TestDir templatesDirectory;
    TestDir proseDir;
    writeTextFile(templatesDirectory.file("page.html"),
                  "{{siteName}}|{{title}}|{{date}}|{{description}}"
                  "{{slot body}}");

    SiteConfig site;
    site.title = "Site";
    site.nav.push_back({"Home", "index.html"});

    Page page;
    page.path = "index.html";
    page.title = "Home";
    site.pages.push_back(page);

    const SnippetSet snippets = requireSnippets({templatesDirectory.file("page.html")});

    const std::vector<SoundnessWarning> warnings =
        requireSoundness(site, snippets, proseDir.path());

    REQUIRE(warnings.size() == 1);
    CHECK_FALSE(warnings[0].missing);
    CHECK(warnings[0].name == "nav");
  }
}

TEST_CASE("checkTemplateSoundness sibling value does not satisfy sibling frame") {
  TestDir templatesDirectory;
  TestDir proseDir;
  // `via` is provided only on the second card, so the first card must not
  // resolve it.
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteName}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}{{slot banner}}");
  writeTextFile(templatesDirectory.file("card.html"), "<div>{{ via }}</div>");

  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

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

  const SnippetSet snippets = requireSnippets(templates);

  const std::vector<SoundnessWarning> warnings =
      requireSoundness(site, snippets, proseDir.path());

  REQUIRE(warnings.size() == 1);
  CHECK(warnings[0].missing == true);
  CHECK(warnings[0].name == "via");
  CHECK(warnings[0].snippet == "card");
  CHECK(warnings[0].hint.starts_with("in 'index.html'"));
  CHECK(warnings[0].hint.find("add the value") != std::string::npos);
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
                "{{siteName}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("shell.html"),
                "<nav>{{ accent }}{{ slot content }}</nav>");
  writeTextFile(templatesDirectory.file("card.html"), "<div>{{ accent }}</div>");

  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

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

  const SnippetSet snippets = requireSnippets(templates);

  CHECK(requireSoundness(site, snippets, proseDir.path()).empty());
}

TEST_CASE("checkTemplateSoundness checks references inside a truthy when") {
  TestDir templatesDirectory;
  TestDir proseDir;
  // The when-branch renders (description is truthy) so the reference it
  // contains must be resolved; 'titel' is a typo and must be reported.
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteName}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("card.html"),
                "<div>{{#when description}}<p>{{ titel }}</p>{{/when}}</div>");

  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

  Element element = makeElement("card");
  element.values["description"] = "Visible";
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html")};

  const SnippetSet snippets = requireSnippets(templates);

  const std::vector<SoundnessWarning> warnings =
      requireSoundness(site, snippets, proseDir.path());

  REQUIRE(warnings.size() == 1);
  CHECK(warnings[0].missing);
  CHECK(warnings[0].name == "titel");
  CHECK(warnings[0].snippet == "card");
  CHECK(warnings[0].line == 1);
  CHECK(warnings[0].column == 30);
  CHECK(warnings[0].hint.starts_with("in 'index.html'"));
  CHECK(warnings[0].hint.find("add the value") != std::string::npos);
}

TEST_CASE("checkTemplateSoundness accepts provided values in truthy when") {
  TestDir templatesDirectory;
  TestDir proseDir;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteName}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("card.html"),
                "<div>{{#when description}}<p>{{ description }}</p>"
                "{{/when}}</div>");

  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

  Element element = makeElement("card");
  element.values["description"] = "Visible";
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html")};

  const SnippetSet snippets = requireSnippets(templates);

  CHECK(requireSoundness(site, snippets, proseDir.path()).empty());
}

TEST_CASE("checkTemplateSoundness ignores references inside a falsy when") {
  TestDir templatesDirectory;
  TestDir proseDir;
  // 'description' is "" so the branch never renders; its contents are an
  // intentional dead zone and must not produce findings.
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteName}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("card.html"),
                "<div>{{#when description}}<p>{{ titel }}</p>{{/when}}</div>");

  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

  Element element = makeElement("card");
  element.values["description"] = "";
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html")};

  const SnippetSet snippets = requireSnippets(templates);

  CHECK(requireSoundness(site, snippets, proseDir.path()).empty());
}

TEST_CASE("checkTemplateSoundness checks when children only for non-empty lists") {
  TestDir templatesDirectory;
  TestDir proseDir;
  // Rendered (list non-empty): children checked, so the typo is caught.
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteName}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("shell.html"),
                "{{#when tags}}<p>{{ tag }}</p>{{/when}}");

  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

  Element element = makeElement("shell");
  element.lists = std::map<std::string, std::vector<ListEntry>>{
      {"tags", {ListEntry{"", {{"tag", "cpp"}}}}}};
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("shell.html")};

  const SnippetSet snippets = requireSnippets(templates);

  const std::vector<SoundnessWarning> warnings =
      requireSoundness(site, snippets, proseDir.path());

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
                "{{siteName}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("shell.html"),
                "{{#when tags}}<p>{{ tag }}</p>{{/when}}");

  SiteConfig site = makeSite();

  Page page = makePage("index.html", "Home");

  Element element = makeElement("shell");
  element.lists = std::map<std::string, std::vector<ListEntry>>{{"tags", {}}};
  page.elements.push_back(element);
  site.pages.push_back(page);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("shell.html")};

  const SnippetSet snippets = requireSnippets(templates);

  CHECK(requireSoundness(site, snippets, proseDir.path()).empty());
}

namespace {

Page expandOneEntryPage(SiteConfig &site, std::vector<std::string> tags = {}) {
  Collection collection;
  collection.name = "posts";
  collection.bodySnippet = "note";
  collection.permalink = "blog/{slug}.html";

  CollectionEntry entry;
  entry.slug = "hello";
  entry.title = "Hello";
  entry.date = "2026-11-01";
  entry.description = "First post.";
  entry.tags = std::move(tags);
  Element note;
  note.snippet = "note";
  note.values["text"] = "Body";
  entry.elements.push_back(std::move(note));
  collection.entries.push_back(std::move(entry));
  site.collections.push_back(std::move(collection));

  const std::expected<void, BuildError> expanded =
      expandCollections(site, false);
  REQUIRE(expanded.has_value());
  REQUIRE(site.pages.size() == 1);
  return site.pages[0];
}

} // namespace

TEST_CASE("checkMetadata passes for expanded collection entries") {
  SiteConfig site;
  site.title = "Blog";
  const Page entry = expandOneEntryPage(site);
  CHECK(entry.kind == PageKind::CollectionEntry);
  CHECK(checkMetadata(site).empty());
}

TEST_CASE("checkInternalLinks decodes percent-encoded internal targets") {
  SiteConfig site = makeSite();

  Page post;
  post.path = "blog/post.html";
  post.title = "Post";
  Element element = makeElement("card");
  element.values["link"] = "caf%C3%A9.html";
  post.elements.push_back(element);
  site.pages.push_back(post);

  Page target;
  target.path = "blog/café.html";
  target.title = "Café";
  site.pages.push_back(target);

  const std::set<std::string> pagePaths = normalizedPagePaths(site);
  CHECK(checkInternalLinks(site, kUnusedProse, pagePaths).empty());

  site.pages[0].elements[0].values["link"] = "%ZZ.html";
  const std::vector<LinkCheckResult> broken =
      checkInternalLinks(site, kUnusedProse, pagePaths);
  REQUIRE(broken.size() == 1);
  CHECK(broken[0].linkTarget == "%ZZ.html");
}

TEST_CASE("checkTemplateSoundness knows collection lists and page tags") {
  TestDir templatesDirectory;
  TestDir proseDirectory;
  writeTextFile(templatesDirectory.file("post.html"),
                "{{siteName}}|{{title}}|{{date}}|{{description}}"
                "{{#each posts}}<a href=\"{{url}}\">{{title}}</a>{{/each}}"
                "{{#each tags}}<span>{{name}}</span>{{/each}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("note.html"), "<p>{{text}}</p>");

  SiteConfig site;
  site.title = "Blog";
  expandOneEntryPage(site, {"Cpp"});
  site.pages[0].layout = "post";

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("post.html"),
      templatesDirectory.file("note.html")};

  const SnippetSet snippets = requireSnippets(templates);

  CHECK(requireSoundness(site, snippets, proseDirectory.path()).empty());
}

TEST_CASE("runAudit reports orphan prose but keeps drafted references") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                "<html>{{slot body}}</html>");
  writeTextFile(templatesDirectory.file("proseContent.html"),
                "<div>{{prose}}</div>");

  TestDir proseDirectory;
  writeTextFile(proseDirectory.file("used.md"), "# Used");
  writeTextFile(proseDirectory.file("draft.md"), "# Draft");
  writeTextFile(proseDirectory.file("orphan.md"), "# Orphan");

  SiteConfig site;
  site.title = "Blog";

  Page index;
  index.path = "index.html";
  index.title = "Home";
  Element body;
  body.snippet = "proseContent";
  body.from = "used.md";
  index.elements.push_back(std::move(body));
  site.pages.push_back(index);

  Collection collection;
  collection.name = "posts";
  collection.bodySnippet = "proseContent";
  collection.permalink = "blog/{slug}.html";
  CollectionEntry draft;
  draft.slug = "secret";
  draft.title = "Secret";
  draft.date = "2026-11-02";
  draft.description = "Draft post.";
  draft.from = "draft.md";
  draft.draft = true;
  collection.entries.push_back(std::move(draft));
  site.collections.push_back(std::move(collection));

  REQUIRE(expandCollections(site, false).has_value());
  REQUIRE(site.pages.size() == 1);

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("proseContent.html")};
  const SnippetSet snippets = requireSnippets(templates);

  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(site, proseDirectory.path());
  REQUIRE(frames.has_value());
  const std::expected<RenderResult, BuildError> rendered =
      renderSite(site, snippets, *frames);
  REQUIRE(rendered.has_value());

  const AuditReport audit =
      runAudit(site, snippets, proseDirectory.path(), rendered->events,
               SiteGraph{site});
  REQUIRE(audit.orphanProse.size() == 1);
  CHECK(audit.orphanProse[0] == "orphan.md");
}

TEST_CASE("checkMetadata exempts generated page kinds") {
  SiteConfig site;

  Page standalone;
  standalone.path = "index.html";
  standalone.title = "Home";
  site.pages.push_back(standalone);

  Page entry;
  entry.path = "blog/one.html";
  entry.kind = PageKind::CollectionEntry;
  entry.title = "One";
  site.pages.push_back(entry);

  Page term;
  term.path = "tags/alpha.html";
  term.kind = PageKind::TaxonomyTerm;
  term.title = "Alpha";
  site.pages.push_back(term);

  Page pagination;
  pagination.path = "blog/index.html";
  pagination.kind = PageKind::Pagination;
  pagination.title = "Page 1";
  site.pages.push_back(pagination);

  const std::vector<MetadataWarning> warnings = checkMetadata(site);
  REQUIRE(warnings.size() == 2);
  CHECK(warnings[0].page == "index.html");
  CHECK(warnings[1].page == "index.html");
}

TEST_CASE("generated pages are valid link targets") {
  SiteConfig site;
  Page index;
  index.path = "index.html";
  index.title = "Home";
  Element link;
  link.snippet = "card";
  link.values["link"] = "tags/alpha.html";
  Element next;
  next.snippet = "card";
  next.values["link"] = "blog/page/2.html";
  index.elements.push_back(std::move(link));
  index.elements.push_back(std::move(next));
  site.pages.push_back(index);

  Page term;
  term.path = "tags/alpha.html";
  term.kind = PageKind::TaxonomyTerm;
  term.title = "Alpha";
  site.pages.push_back(term);

  Page pagination;
  pagination.path = "blog/page/2.html";
  pagination.kind = PageKind::Pagination;
  pagination.title = "Page 2";
  site.pages.push_back(pagination);

  CHECK(checkInternalLinks(site, kUnusedProse, normalizedPagePaths(site)).empty());
}

TEST_CASE("soundness treats generated names as provided") {
  TestDir templatesDirectory;
  TestDir proseDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                "{{siteName}}|{{title}}|{{date}}|{{description}}"
                "{{slot body}}");
  writeTextFile(templatesDirectory.file("note.html"), "<p>{{text}}</p>");
  writeTextFile(templatesDirectory.file("post.html"),
                "{{#each tags}}<a href=\"{{url}}\">{{name}}</a>{{/each}}"
                "{{#each related}}{{title}}|{{sharedTagCount}}{{/each}}"
                "{{prevPostUrl}}|{{nextPostUrl}}{{slot body}}");
  writeTextFile(templatesDirectory.file("tag.html"),
                "{{taxonomy}}|{{term}}|{{termSlug}}|{{termUrl}}"
                "{{#each entries}}{{title}}|{{url}}{{/each}}{{slot body}}");
  writeTextFile(templatesDirectory.file("list.html"),
                "{{pageNumber}}|{{totalPages}}|{{prevPageUrl}}|"
                "{{nextPageUrl}}|{{firstPageUrl}}|{{lastPageUrl}}"
                "{{#each posts}}{{title}}|{{url}}{{/each}}{{slot body}}");

  SiteConfig site;
  site.title = "Blog";

  Page index;
  index.path = "index.html";
  index.title = "Home";
  index.date = "2026-11-04";
  index.description = "Home.";
  site.pages.push_back(index);

  Collection collection;
  collection.name = "posts";
  collection.bodySnippet = "note";
  collection.permalink = "blog/{slug}.html";
  collection.sort = CollectionSort::DateDesc;
  collection.related = 2;
  collection.paginate = PaginationConfig{
      .pageSize = 1,
      .firstPath = "blog/index.html",
      .permalink = "blog/page/{page}.html",
      .layout = "list",
      .title = "",
      .description = "",
  };

  const auto addEntry = [&](std::string slug, std::string date,
                            std::vector<std::string> tags) {
    CollectionEntry entry;
    entry.slug = std::move(slug);
    entry.title = "Title";
    entry.date = std::move(date);
    entry.description = "Description";
    entry.layout = "post";
    entry.tags = std::move(tags);
    Element note;
    note.snippet = "note";
    note.values["text"] = "Body";
    entry.elements.push_back(std::move(note));
    collection.entries.push_back(std::move(entry));
  };
  addEntry("one", "2026-11-01", {"Alpha"});
  addEntry("two", "2026-11-02", {"alpha"});
  site.collections.push_back(collection);
  site.taxonomies.push_back(TaxonomyConfig{
      .name = "tags",
      .collections = {"posts"},
      .permalink = "tags/{term}.html",
      .layout = "tag",
      .title = "{term}",
      .description = "",
  });

  REQUIRE(expandCollections(site, false).has_value());
  REQUIRE(expandTaxonomies(site).has_value());
  REQUIRE(expandPagination(site).has_value());

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("note.html"),
      templatesDirectory.file("post.html"),
      templatesDirectory.file("tag.html"),
      templatesDirectory.file("list.html")};
  const SnippetSet snippets = requireSnippets(templates);

  CHECK(requireSoundness(site, snippets, proseDirectory.path()).empty());
}

TEST_CASE("runDoctor checks rendered layout links and static assets") {
  TestDir templatesDirectory;
  writeTextFile(
      templatesDirectory.file("page.html"),
      R"(<html><head><link rel="stylesheet" href="{{rootPrefix}}style.css"></head><body><nav>{{#each nav}}<a href="{{url}}">{{text}}</a>{{/each}}</nav><a href="{{rootPrefix}}index.html">home</a><a href="{{rootPrefix}}missing.html">missing</a><img src="{{rootPrefix}}missing.png"><video poster="{{rootPrefix}}missing-poster.jpg"></video><form action="{{rootPrefix}}missing-action.html"></form><object data="{{rootPrefix}}missing-data.pdf"></object><img srcset="{{rootPrefix}}missing-1x.png 1x, {{rootPrefix}}missing-2x.png 2x">{{slot body}}</body></html>)");
  TestDir proseDirectory;
  TestDir staticDirectory;
  writeTextFile(staticDirectory.file("style.css"), "body{}");

  SiteConfig site = makeSite();
  site.nav.push_back(NavLink{"Missing", "missing-nav.html"});
  Page index = makePage("index.html", "Home");
  index.layout = "page";
  site.pages.push_back(index);
  Page nested = makePage("blog/post.html", "Post");
  nested.layout = "page";
  site.pages.push_back(nested);

  const SnippetSet snippets =
      requireSnippets({templatesDirectory.file("page.html")});
  const std::expected<std::vector<std::string>, BuildError> staticPaths =
      listStaticFiles(staticDirectory.path());
  REQUIRE(staticPaths.has_value());

  const SiteGraph graph{site};
  const std::expected<AuditReport, BuildError> report =
      runDoctor(site, snippets, proseDirectory.path(), graph, *staticPaths,
                staticDirectory.path());
  REQUIRE(report.has_value());
  CHECK(report->hasErrors());

  bool missingHtml = false;
  bool missingPng = false;
  bool missingPoster = false;
  bool missingAction = false;
  bool missingData = false;
  bool missingSrcset = false;
  bool styleReported = false;
  size_t navFindings = 0;
  for (const LinkCheckResult &link : report->brokenLinks) {
    missingHtml = missingHtml || link.linkTarget.ends_with("missing.html");
    missingPng = missingPng || link.linkTarget.ends_with("missing.png");
    missingPoster =
        missingPoster || link.linkTarget.ends_with("missing-poster.jpg");
    missingAction =
        missingAction || link.linkTarget.ends_with("missing-action.html");
    missingData = missingData || link.linkTarget.ends_with("missing-data.pdf");
    missingSrcset = missingSrcset ||
                    link.linkTarget.ends_with("missing-1x.png") ||
                    link.linkTarget.ends_with("missing-2x.png");
    styleReported = styleReported || link.linkTarget.ends_with("style.css");
    navFindings += link.linkTarget == "missing-nav.html" ? 1 : 0;
    CHECK_FALSE(link.hint.empty());
  }
  CHECK(missingHtml);
  CHECK(missingPng);
  CHECK(missingPoster);
  CHECK(missingAction);
  CHECK(missingData);
  CHECK(missingSrcset);
  CHECK_FALSE(styleReported);
  CHECK(navFindings == 1);
}

TEST_CASE("runDoctor suggests rootPrefix for a nested raw asset URL") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><head><link rel="stylesheet" href="style.css"></head><body>{{slot body}}</body></html>)");
  TestDir proseDirectory;
  TestDir staticDirectory;
  writeTextFile(staticDirectory.file("style.css"), "body{}");

  SiteConfig site = makeSite();
  Page index = makePage("index.html", "Home");
  index.layout = "page";
  site.pages.push_back(index);
  Page nested = makePage("blog/post.html", "Post");
  nested.layout = "page";
  site.pages.push_back(nested);

  const SnippetSet snippets =
      requireSnippets({templatesDirectory.file("page.html")});
  const std::expected<std::vector<std::string>, BuildError> staticPaths =
      listStaticFiles(staticDirectory.path());
  REQUIRE(staticPaths.has_value());

  const SiteGraph graph{site};
  const std::expected<AuditReport, BuildError> report =
      runDoctor(site, snippets, proseDirectory.path(), graph, *staticPaths,
                staticDirectory.path());
  REQUIRE(report.has_value());
  REQUIRE(report->brokenLinks.size() == 1);
  CHECK(report->brokenLinks[0].sourcePage == "blog/post.html");
  CHECK(report->brokenLinks[0].linkTarget == "style.css");
  CHECK(report->brokenLinks[0].hint.find("{{rootPrefix}}style.css") !=
        std::string::npos);
}

TEST_CASE("runDoctor validates url and import references in static css") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>{{slot body}}</body></html>)");
  TestDir proseDirectory;
  TestDir staticDirectory;
  std::error_code ec;
  std::filesystem::create_directories(staticDirectory.file("css/nested"), ec);
  REQUIRE_FALSE(ec);
  std::filesystem::create_directories(staticDirectory.file("img"), ec);
  REQUIRE_FALSE(ec);
  writeTextFile(staticDirectory.file("css/site.css"), R"CSS(
/* url("../missing-comment.png") */
@import "theme.css";
@import url('nested/more.css');
@import url("../missing-import.css");
body {
  background: url("../img/hero.png");
  background-image: url("../img/missing-bg.png"), url(../img/missing-bg.png);
  cursor: url("data:image/svg+xml;base64,AAAA"), url("#fragment");
  mask: url("https://example.com/mask.svg");
  content: "url(not-a-reference.png)";
  font-family: local("Local Font");
  src: local("Local Font"), url("../img/font.woff2");
}
)CSS");
  writeTextFile(staticDirectory.file("css/theme.css"), "body{}");
  writeTextFile(staticDirectory.file("css/nested/more.css"), "body{}");
  writeTextFile(staticDirectory.file("img/hero.png"), "");
  writeTextFile(staticDirectory.file("img/font.woff2"), "");

  SiteConfig site = makeSite();
  Page index = makePage("index.html");
  index.layout = "page";
  site.pages.push_back(index);

  const SnippetSet snippets =
      requireSnippets({templatesDirectory.file("page.html")});
  const std::expected<std::vector<std::string>, BuildError> staticPaths =
      listStaticFiles(staticDirectory.path());
  REQUIRE(staticPaths.has_value());

  const SiteGraph graph{site};
  const std::expected<AuditReport, BuildError> report =
      runDoctor(site, snippets, proseDirectory.path(), graph, *staticPaths,
                staticDirectory.path());
  REQUIRE(report.has_value());
  REQUIRE(report->brokenLinks.size() == 2);
  CHECK(report->warnings.empty());

  std::set<std::string> targets;
  for (const LinkCheckResult &link : report->brokenLinks) {
    CHECK(link.sourcePage == "css/site.css");
    CHECK_FALSE(link.hint.empty());
    CHECK(link.hint.find("{{rootPrefix}}") == std::string::npos);
    targets.insert(link.linkTarget);
  }
  CHECK(targets == std::set<std::string>{"../img/missing-bg.png",
                                         "../missing-import.css"});
  for (const LinkCheckResult &link : report->brokenLinks) {
    if (link.linkTarget == "../img/missing-bg.png") {
      CHECK(link.hint ==
            "check the path or add a page/static file at 'img/missing-bg.png'");
    }
    if (link.linkTarget == "../missing-import.css") {
      CHECK(link.hint == "check the path or add a page/static file at "
                         "'missing-import.css'");
    }
  }
}

TEST_CASE("runDoctor warns when a static css file cannot be read") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>{{slot body}}</body></html>)");
  TestDir proseDirectory;
  TestDir staticDirectory;
  const std::filesystem::path stylesheet =
      staticDirectory.file("broken.css");
  writeTextFile(stylesheet, "body{}");

  std::error_code ec;
  std::filesystem::permissions(stylesheet, std::filesystem::perms::none,
                               std::filesystem::perm_options::replace, ec);
  REQUIRE_FALSE(ec);
  std::ifstream probe(stylesheet);
  if (probe.good()) {
    // Permission checks do not apply to privileged test runners.
    std::filesystem::permissions(
        stylesheet, std::filesystem::perms::owner_read |
                        std::filesystem::perms::owner_write,
        std::filesystem::perm_options::replace, ec);
    return;
  }

  SiteConfig site = makeSite();
  Page index = makePage("index.html");
  index.layout = "page";
  site.pages.push_back(index);

  const SnippetSet snippets =
      requireSnippets({templatesDirectory.file("page.html")});
  const std::expected<std::vector<std::string>, BuildError> staticPaths =
      listStaticFiles(staticDirectory.path());
  REQUIRE(staticPaths.has_value());

  const SiteGraph graph{site};
  const std::expected<AuditReport, BuildError> report =
      runDoctor(site, snippets, proseDirectory.path(), graph, *staticPaths,
                staticDirectory.path());

  std::filesystem::permissions(
      stylesheet,
      std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
      std::filesystem::perm_options::replace, ec);

  REQUIRE(report.has_value());
  CHECK(report->brokenLinks.empty());
  REQUIRE(report->warnings.size() == 1);
  CHECK(report->warnings[0].source == "broken.css");
  CHECK(report->warnings[0].message.find("can't read file") !=
        std::string::npos);
  CHECK(report->warnings[0].hint.find("permissions") != std::string::npos);
  CHECK(report->warningCount() >= 1);
}
