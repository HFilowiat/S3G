// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "TestDir.hpp"
#include "renderer.hpp"
#include "seo.hpp"
#include "site.hpp"
#include <doctest/doctest.h>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace {
///@brief Writes simple snippets: page, navbar, link and card
void writeDefaultSnippets(const TestDir &directory) {
  writeTextFile(
      directory.file("page.html"),
      R"(<html><head><title>{{siteTitle}} - {{title}}</title></head><body><nav>{{navbar}}</nav>{{items}}</body></html>)");
  writeTextFile(directory.file("navbar.html"), R"(<nav>{{items}}</nav>)");
  writeTextFile(directory.file("link.html"),
                R"(<a href="{{href}}">{{text}}</a>)");
  writeTextFile(directory.file("card.html"), R"(<div>{{name}}</div>)");
}

///@brief Template paths for the default snippet set
///@param directory directory that contains the snippets
///@return File paths for generateSite
std::vector<std::filesystem::path>
defaultSnippetPaths(const TestDir &directory) {
  return {directory.file("page.html"), directory.file("navbar.html"),
          directory.file("link.html"), directory.file("card.html")};
}

///@brief A minimal site, one page, one card element, no navigation.
///@return A SiteConfig for generateSite
SiteConfig minimalSite() {
  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "card";
  element.values["name"] = "Hello";
  page.elements.push_back(element);
  site.pages.push_back(page);
  return site;
}

///@brief An empty prose directory for tests that don't use prose
///@param parent Parent directory to create the prose dir in
///@return Path to the prose directory
std::filesystem::path ensureProseDir(const TestDir &parent) {
  std::filesystem::path proseDir = parent.file("prose");
  std::filesystem::create_directories(proseDir);
  return proseDir;
}

} // namespace

TEST_CASE("generateSite renders a complete page") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.nav.push_back(NavLink{"Home", "index.html"});
  site.nav.push_back(NavLink{"About", "about.html"});

  TestDir outputDirectory;
  const std::vector<std::filesystem::path> templates =
      defaultSnippetPaths(templatesDirectory);

  REQUIRE(generateSite(site, templates, outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));

  CHECK(output.find("Site - Home") != std::string::npos);
  CHECK(output.find(R"(<a href="index.html">Home</a>)") != std::string::npos);
  CHECK(output.find(R"(<a href="about.html">About</a>)") != std::string::npos);
  CHECK(output.find("Hello") != std::string::npos);
  CHECK(output.find("{{") == std::string::npos);
}

TEST_CASE("generateSite renders nested items") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  writeTextFile(templatesDirectory.file("card.html"),
                R"(<div>{{name}} {{items}}</div>)");
  writeTextFile(templatesDirectory.file("bullet.html"), R"(<li>{{text}}</li>)");

  SiteConfig site = minimalSite();

  Element &card = site.pages[0].elements[0];
  card.values["name"] = "List";
  card.items = std::vector<Element>{
      Element{"bullet",
              {{"text", "First"}},
              std::nullopt,
              std::nullopt,
              std::nullopt},
      Element{"bullet",
              {{"text", "Second"}},
              std::nullopt,
              std::nullopt,
              std::nullopt},
  };

  TestDir outputDirectory;

  std::vector<std::filesystem::path> templates =
      defaultSnippetPaths(templatesDirectory);

  templates.push_back(templatesDirectory.file("bullet.html"));

  REQUIRE(generateSite(site, templates, outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));

  CHECK(output.find("<li>First</li>") != std::string::npos);
  CHECK(output.find("<li>Second</li>") != std::string::npos);
  CHECK(output.find("List") != std::string::npos);
}

// NOTE: not sure if this behaviour is the right choice, leaving the
// placeholders could be easier to debug for a user
TEST_CASE("generateSite strips unset placeholders") {
  TestDir templatesDirectory;

  writeDefaultSnippets(templatesDirectory);

  writeTextFile(templatesDirectory.file("card.html"),
                R"(<div>{{name}} {{missing}}</div>)");

  TestDir outputDirectory;

  REQUIRE(generateSite(minimalSite(), defaultSnippetPaths(templatesDirectory),
                       outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  std::string output = readTextFile(outputDirectory.file("index.html"));

  CHECK(output.find("Hello") != std::string::npos);
  CHECK(output.find("{{") == std::string::npos);
}

TEST_CASE("generateSite fails on unknown snippet") {
  TestDir templatesDirectory;

  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();

  site.pages[0].elements[0].snippet = "ghost";
  TestDir outputDirectory;

  CHECK_FALSE(generateSite(site, defaultSnippetPaths(templatesDirectory),
                           outputDirectory.path(),
                           ensureProseDir(outputDirectory)));
}

TEST_CASE("generateSite fails on empty page path") {
  TestDir templatesDirectory;

  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].path = "";

  TestDir outputDirectory;

  CHECK_FALSE(generateSite(site, defaultSnippetPaths(templatesDirectory),
                           outputDirectory.path(),
                           ensureProseDir(outputDirectory)));
}

TEST_CASE("generateSite fails on duplicate page paths") {
  TestDir templatesDirectory;

  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();

  Page copy = site.pages[0];
  site.pages.push_back(copy);

  TestDir outputDirectory;

  CHECK_FALSE(generateSite(site, defaultSnippetPaths(templatesDirectory),
                           outputDirectory.path(),
                           ensureProseDir(outputDirectory)));
}

TEST_CASE("generateSite writes into nested output directories") {
  TestDir templatesDirectory;

  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].path = "sub/dir/index.html";

  TestDir outputDirectory;

  REQUIRE(generateSite(site, defaultSnippetPaths(templatesDirectory),
                       outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::filesystem::path nested =
      outputDirectory.file("sub/dir/index.html");

  REQUIRE(std::filesystem::exists(nested));

  const std::string output = readTextFile(nested);

  CHECK(output.find("Hello") != std::string::npos);
}

// NOTE: Just to make sure to lock this in, since this is half the point of
// this project.
TEST_CASE("generateSite output is deterministic") {
  TestDir templatesDirectory;

  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.nav.push_back(NavLink{"Home", "index.html"});

  const std::vector<std::filesystem::path> templates =
      defaultSnippetPaths(templatesDirectory);

  TestDir outputDirectory;

  const std::filesystem::path proseDir = ensureProseDir(outputDirectory);

  REQUIRE(
      generateSite(site, templates, outputDirectory.file("first"), proseDir));
  REQUIRE(
      generateSite(site, templates, outputDirectory.file("second"), proseDir));

  const std::string first =
      readTextFile(outputDirectory.file("first/index.html"));
  const std::string second =
      readTextFile(outputDirectory.file("second/index.html"));

  CHECK(first == second);
}

TEST_CASE("generateSite fails on duplicate snippet names") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>{{items}}</body></html>)");
  writeTextFile(templatesDirectory.file("navbar.html"),
                R"(<nav>{{items}}</nav>)");
  writeTextFile(templatesDirectory.file("link.html"),
                R"(<a href="{{href}}">{{text}}</a>)");

  // Duplicate: two snippets with the same stem "card"
  std::filesystem::create_directories(templatesDirectory.file("sub"));
  writeTextFile(templatesDirectory.file("card.html"), R"(<div>{{name}}</div>)");
  writeTextFile(templatesDirectory.file("sub/card.html"),
                R"(<span>{{name}}</span>)");

  SiteConfig site = minimalSite();

  std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("navbar.html"),
      templatesDirectory.file("link.html"),
      templatesDirectory.file("card.html"),
      templatesDirectory.file("sub/card.html")};

  TestDir outputDirectory;

  CHECK_FALSE(generateSite(site, templates, outputDirectory.path(),
                           ensureProseDir(outputDirectory)));
}

TEST_CASE("generateSite fails on non-html page path") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].path = "index.txt";

  TestDir outputDirectory;

  CHECK_FALSE(generateSite(site, defaultSnippetPaths(templatesDirectory),
                           outputDirectory.path(),
                           ensureProseDir(outputDirectory)));
}

TEST_CASE("generateSite renders each lists") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>{{items}}</body></html>)");
  writeTextFile(templatesDirectory.file("list.html"),
                R"({{#each posts}}<div>{{title}}</div>{{/each}})");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "list";
  element.lists = std::map<std::string, std::vector<ListEntry>>{
      {"posts",
       {ListEntry{"", {{"title", "Hello"}}},
        ListEntry{"", {{"title", "World"}}}}}};
  page.elements.push_back(std::move(element));
  site.pages.push_back(std::move(page));

  TestDir outputDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("list.html")};

  REQUIRE(generateSite(site, templates, outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));

  CHECK(output.find("<div>Hello</div>") != std::string::npos);
  CHECK(output.find("<div>World</div>") != std::string::npos);
  CHECK(output.find("{{") == std::string::npos);
}

TEST_CASE("generateSite renders prose from file") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>{{items}}</body></html>)");
  writeTextFile(templatesDirectory.file("prose.html"), R"({{prose}})");

  TestDir proseDirectory;
  writeTextFile(proseDirectory.file("intro.md"), "# Hello");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "prose";
  element.from = "intro.md";
  page.elements.push_back(std::move(element));
  site.pages.push_back(std::move(page));

  TestDir outputDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("prose.html")};

  REQUIRE(generateSite(site, templates, outputDirectory.path(),
                       proseDirectory.path()));

  const std::string output = readTextFile(outputDirectory.file("index.html"));

  CHECK(output.find("<h1>Hello</h1>") != std::string::npos);
}

TEST_CASE("generateSite fails on missing prose file") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>{{prose}}</body></html>)");

  TestDir proseDirectory;

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "page";
  element.from = "missing.md";
  page.elements.push_back(std::move(element));
  site.pages.push_back(std::move(page));

  TestDir outputDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html")};

  CHECK_FALSE(generateSite(site, templates, outputDirectory.path(),
                           proseDirectory.path()));
}

TEST_CASE("generateSite fails when prose path escapes directory") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>{{prose}}</body></html>)");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "page";
  element.from = "../secret.md";
  page.elements.push_back(std::move(element));
  site.pages.push_back(std::move(page));

  TestDir outputDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html")};

  CHECK_FALSE(generateSite(site, templates, outputDirectory.path(),
                           outputDirectory.path()));
}

TEST_CASE("generateSite strips unset prose placeholder") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>{{prose}}</body></html>)");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "page";
  page.elements.push_back(std::move(element));
  site.pages.push_back(std::move(page));

  TestDir outputDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html")};

  REQUIRE(generateSite(site, templates, outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));

  CHECK(output.find("{{") == std::string::npos);
  CHECK(output.find("prose") == std::string::npos);
}

TEST_CASE(
    "generateSite with writeOutput = false does not create output directory") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  TestDir outputDirectory;

  REQUIRE(generateSite(site, defaultSnippetPaths(templatesDirectory),
                       outputDirectory.path(), ensureProseDir(outputDirectory),
                       false));

  CHECK_FALSE(std::filesystem::exists(outputDirectory.file("index.html")));
}

TEST_CASE("generateSite with writeOutput = false catches errors") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].elements[0].snippet = "ghost";
  TestDir outputDirectory;

  CHECK_FALSE(generateSite(site, defaultSnippetPaths(templatesDirectory),
                           outputDirectory.path(),
                           ensureProseDir(outputDirectory), false));
}

TEST_CASE("generateJsonLd produces valid WebPage structured data") {
  SiteConfig site;
  site.title = "Site";
  site.url = "https://example.com";

  Page page;
  page.path = "about.html";
  page.title = "About";
  page.description = "About us";
  page.date = "2026-01-01";

  std::string json = generateJsonLd(page, site);
  CHECK(json.find("\"@type\": \"WebPage\"") != std::string::npos);
  CHECK(json.find("\"name\": \"About\"") != std::string::npos);
  CHECK(json.find("\"description\": \"About us\"") != std::string::npos);
  CHECK(json.find("\"url\": \"https://example.com/about.html") !=
        std::string::npos);
  CHECK(json.find("\"dateModified\": \"2026-01-01\"") != std::string::npos);
}

TEST_CASE(
    "generateJsonLd escapes special characters in title and description") {
  SiteConfig site;
  site.title = "Site";
  site.url = "https://example.com";

  Page page;
  page.path = "about.html";
  page.title = "He said \"hello\"";
  page.description = "A\\backslash\nand newline";
  page.date = "2026-01-01";

  std::string json = generateJsonLd(page, site);
  CHECK(json.find("\"He said \\\"hello\\\"\"") != std::string::npos);
  CHECK(json.find("A\\\\backslash\\nand newline") != std::string::npos);
  CHECK(json.find("\\n") != std::string::npos);
}

TEST_CASE("generateOpenGraph escapes HTML special characters in attributes") {
  Page page;
  page.title = "Tom & Jerry <2>";
  page.description = "He said \"hi\"";

  std::string og = generateOpenGraph(page);
  CHECK(og.find("Tom &amp; Jerry &lt;2&gt;") != std::string::npos);
  CHECK(og.find("He said &quot;hi&quot;") != std::string::npos);
}

TEST_CASE("generateOpenGraph produces og meta tags") {
  Page page;
  page.title = "About";
  page.description = "About us";

  std::string og = generateOpenGraph(page);
  CHECK(og.find("og:title") != std::string::npos);
  CHECK(og.find("og:description") != std::string::npos);
  CHECK(og.find("og:type") != std::string::npos);
}

TEST_CASE("generateSite injects jsonLd when enabled") {
  TestDir templatesDirectory;
  writeTextFile(
      templatesDirectory.file("page.html"),
      R"(<html><head>{{jsonLd}}</head><body>{{items}}</body></html>)");

  SiteConfig site;
  site.title = "Site";
  site.jsonLd = true;

  Page page;
  page.path = "index.html";
  page.title = "Home";
  page.date = "2026-01-01";
  site.pages.push_back(page);

  TestDir outputDirectory;
  std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html")};

  REQUIRE(generateSite(site, templates, outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("@type") != std::string::npos);
}

TEST_CASE("generateSite skips jsonLd when disabled") {
  TestDir templatesDirectory;
  writeTextFile(
      templatesDirectory.file("page.html"),
      R"(<html><head>{{jsonLd}}</head><body>{{items}}</body></html>)");

  SiteConfig site;
  site.title = "Site";
  site.jsonLd = false;

  Page page;
  page.path = "index.html";
  page.title = "Home";
  page.date = "2026-01-01";
  site.pages.push_back(page);

  TestDir outputDirectory;
  std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html")};

  REQUIRE(generateSite(site, templates, outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("@type") == std::string::npos);
}
