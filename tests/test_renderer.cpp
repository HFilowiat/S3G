// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "TestDir.hpp"
#include "renderer.hpp"
#include "seo.hpp"
#include "site.hpp"
#include <doctest/doctest.h>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

using namespace s3g;

namespace {
///@brief Writes simple snippets: page, navbar, link and card
void writeDefaultSnippets(const TestDir &directory) {
  writeTextFile(
      directory.file("page.html"),
      R"(<html><head><title>{{siteTitle}} - {{title}}</title></head><body><nav>{{slot navbar}}</nav>{{slot body}}</body></html>)");
  writeTextFile(directory.file("navbar.html"),
                R"(<nav>{{slot navLinks}}</nav>)");
  writeTextFile(directory.file("link.html"),
                R"(<a href="{{href}}">{{text}}</a>)");
  writeTextFile(directory.file("card.html"), R"(<div>{{name}}</div>)");
}

///@brief Template paths for the default snippet set
///@param directory directory that contains the snippets
///@return File paths for loadSnippets
std::vector<std::filesystem::path>
defaultSnippetPaths(const TestDir &directory) {
  return {directory.file("page.html"), directory.file("navbar.html"),
          directory.file("link.html"), directory.file("card.html")};
}

///@brief Compiles snippets, failing the test if compilation fails
///@param paths Full paths to the .html snippet templates
///@return The compiled snippet set
SnippetSet requireSnippets(const std::vector<std::filesystem::path> &paths) {
  const std::expected<SnippetSet, s3g::BuildError> snippets = loadSnippets(paths);
  REQUIRE(snippets.has_value());
  return *snippets;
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

  REQUIRE(generateSite(
      site, requireSnippets(defaultSnippetPaths(templatesDirectory)),
      outputDirectory.path(), ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));

  CHECK(output.find("Site - Home") != std::string::npos);
  CHECK(output.find(R"(<a href="index.html">Home</a>)") != std::string::npos);
  CHECK(output.find(R"(<a href="about.html">About</a>)") != std::string::npos);
  CHECK(output.find("Hello") != std::string::npos);
  CHECK(output.find("{{") == std::string::npos);
}

TEST_CASE("generateSite renders nested slots") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  writeTextFile(templatesDirectory.file("card.html"),
                R"(<div>{{name}} {{slot items}}</div>)");
  writeTextFile(templatesDirectory.file("bullet.html"), R"(<li>{{text}}</li>)");

  SiteConfig site = minimalSite();

  Element bulletFirst;
  bulletFirst.snippet = "bullet";
  bulletFirst.values["text"] = "First";

  Element bulletSecond;
  bulletSecond.snippet = "bullet";
  bulletSecond.values["text"] = "Second";

  Element &card = site.pages[0].elements[0];
  card.values["name"] = "List";
  card.slots["items"].push_back(std::move(bulletFirst));
  card.slots["items"].push_back(std::move(bulletSecond));

  TestDir outputDirectory;

  std::vector<std::filesystem::path> templates =
      defaultSnippetPaths(templatesDirectory);

  templates.push_back(templatesDirectory.file("bullet.html"));

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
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

  REQUIRE(generateSite(
      minimalSite(), requireSnippets(defaultSnippetPaths(templatesDirectory)),
      outputDirectory.path(), ensureProseDir(outputDirectory)));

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

  CHECK_FALSE(generateSite(
      site, requireSnippets(defaultSnippetPaths(templatesDirectory)),
      outputDirectory.path(), ensureProseDir(outputDirectory)));
}

TEST_CASE("generateSite fails on empty page path") {
  TestDir templatesDirectory;

  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].path = "";

  TestDir outputDirectory;

  CHECK_FALSE(generateSite(
      site, requireSnippets(defaultSnippetPaths(templatesDirectory)),
      outputDirectory.path(), ensureProseDir(outputDirectory)));
}

TEST_CASE("generateSite fails on duplicate page paths") {
  TestDir templatesDirectory;

  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();

  Page copy = site.pages[0];
  site.pages.push_back(copy);

  TestDir outputDirectory;

  CHECK_FALSE(generateSite(
      site, requireSnippets(defaultSnippetPaths(templatesDirectory)),
      outputDirectory.path(), ensureProseDir(outputDirectory)));
}

TEST_CASE("generateSite writes into nested output directories") {
  TestDir templatesDirectory;

  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].path = "sub/dir/index.html";

  TestDir outputDirectory;

  REQUIRE(generateSite(
      site, requireSnippets(defaultSnippetPaths(templatesDirectory)),
      outputDirectory.path(), ensureProseDir(outputDirectory)));

  const std::filesystem::path nested =
      outputDirectory.file("sub/dir/index.html");

  REQUIRE(std::filesystem::exists(nested));

  const std::string output = readTextFile(nested);

  CHECK(output.find("Hello") != std::string::npos);
}

TEST_CASE("generateSite output is deterministic") {
  TestDir templatesDirectory;

  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.nav.push_back(NavLink{"Home", "index.html"});

  const SnippetSet snippets =
      requireSnippets(defaultSnippetPaths(templatesDirectory));

  TestDir outputDirectory;

  const std::filesystem::path proseDir = ensureProseDir(outputDirectory);

  REQUIRE(
      generateSite(site, snippets, outputDirectory.file("first"), proseDir));
  REQUIRE(
      generateSite(site, snippets, outputDirectory.file("second"), proseDir));

  const std::string first =
      readTextFile(outputDirectory.file("first/index.html"));
  const std::string second =
      readTextFile(outputDirectory.file("second/index.html"));

  CHECK(first == second);
}

TEST_CASE("loadSnippets fails on duplicate snippet names") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>{{slot body}}</body></html>)");
  writeTextFile(templatesDirectory.file("navbar.html"),
                R"(<nav>{{slot body}}</nav>)");
  writeTextFile(templatesDirectory.file("link.html"),
                R"(<a href="{{href}}">{{text}}</a>)");

  std::filesystem::create_directories(templatesDirectory.file("sub"));
  writeTextFile(templatesDirectory.file("card.html"), R"(<div>{{name}}</div>)");
  writeTextFile(templatesDirectory.file("sub/card.html"),
                R"(<span>{{name}}</span>)");

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("navbar.html"),
      templatesDirectory.file("link.html"),
      templatesDirectory.file("card.html"),
      templatesDirectory.file("sub/card.html")};

  const std::expected<SnippetSet, s3g::BuildError> snippets =
      loadSnippets(templates);

  CHECK_FALSE(snippets.has_value());
}

TEST_CASE("generateSite fails on non-html page path") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].path = "index.txt";

  TestDir outputDirectory;

  CHECK_FALSE(generateSite(
      site, requireSnippets(defaultSnippetPaths(templatesDirectory)),
      outputDirectory.path(), ensureProseDir(outputDirectory)));
}

TEST_CASE("renderSite renders pages in memory in config order") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.nav.push_back(NavLink{"Home", "index.html"});

  Page about;
  about.path = "about.html";
  about.title = "About";
  Element aboutCard;
  aboutCard.snippet = "card";
  aboutCard.values["name"] = "About card";
  about.elements.push_back(aboutCard);
  site.pages.push_back(about);

  TestDir outputDirectory;
  TestDir proseDirectory;

  const std::expected<std::vector<RenderedPage>, s3g::BuildError> pages =
      renderSite(site, requireSnippets(defaultSnippetPaths(templatesDirectory)),
                 proseDirectory.path());

  REQUIRE(pages.has_value());
  REQUIRE(pages->size() == 2);

  CHECK((*pages)[0].path == "index.html");
  CHECK((*pages)[0].html.find("Site - Home") != std::string::npos);
  CHECK((*pages)[0].html.find("<a href=\"index.html\">Home</a>") !=
        std::string::npos);
  CHECK((*pages)[0].html.find("Hello") != std::string::npos);

  CHECK((*pages)[1].path == "about.html");
  CHECK((*pages)[1].html.find("Site - About") != std::string::npos);
  CHECK((*pages)[1].html.find("About card") != std::string::npos);

  CHECK(std::filesystem::is_empty(outputDirectory.path()));
}

TEST_CASE("generateSite leaves no output directory when rendering fails") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].elements[0].snippet = "ghost";

  TestDir outputDirectory;
  TestDir proseDirectory;

  CHECK_FALSE(generateSite(
      site, requireSnippets(defaultSnippetPaths(templatesDirectory)),
      outputDirectory.path(), proseDirectory.path()));

  CHECK(std::filesystem::is_empty(outputDirectory.path()));
}

TEST_CASE("generateSite renders each lists") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>{{slot body}}</body></html>)");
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

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));

  CHECK(output.find("<div>Hello</div>") != std::string::npos);
  CHECK(output.find("<div>World</div>") != std::string::npos);
  CHECK(output.find("{{") == std::string::npos);
}

TEST_CASE("generateSite renders prose from file") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>{{slot body}}</body></html>)");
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

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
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

  CHECK_FALSE(generateSite(site, requireSnippets(templates),
                           outputDirectory.path(), proseDirectory.path()));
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

  CHECK_FALSE(generateSite(site, requireSnippets(templates),
                           outputDirectory.path(), outputDirectory.path()));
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

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));

  CHECK(output.find("{{") == std::string::npos);
  CHECK(output.find("prose") == std::string::npos);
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

  std::string json = detail::generateJsonLd(page, site);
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

  std::string json = detail::generateJsonLd(page, site);
  CHECK(json.find("\"He said \\\"hello\\\"\"") != std::string::npos);
  CHECK(json.find("A\\\\backslash\\nand newline") != std::string::npos);
  CHECK(json.find("\\n") != std::string::npos);
}

TEST_CASE("generateJsonLd neutralizes script-context escapes") {
  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "about.html";
  page.title = "</script><script>alert(1)</script>";
  page.description = "a<b&c>d";

  std::string json = detail::generateJsonLd(page, site);

  CHECK(json.find("</script><script>") == std::string::npos);
  CHECK(json.find("\\u003c/script\\u003e") != std::string::npos);
  CHECK(json.find("a\\u003cb\\u0026c\\u003ed") != std::string::npos);
}

TEST_CASE("generateOpenGraph escapes HTML special characters in attributes") {
  Page page;
  page.title = "Tom & Jerry <2>";
  page.description = "He said \"hi\"";

  std::string og = detail::generateOpenGraph(page);
  CHECK(og.find("Tom &amp; Jerry &lt;2&gt;") != std::string::npos);
  CHECK(og.find("He said &quot;hi&quot;") != std::string::npos);
}

TEST_CASE("generateOpenGraph produces og meta tags") {
  Page page;
  page.title = "About";
  page.description = "About us";

  std::string og = detail::generateOpenGraph(page);
  CHECK(og.find("og:title") != std::string::npos);
  CHECK(og.find("og:description") != std::string::npos);
  CHECK(og.find("og:type") != std::string::npos);
}

TEST_CASE("generateSite injects jsonLd when enabled") {
  TestDir templatesDirectory;
  writeTextFile(
      templatesDirectory.file("page.html"),
      R"(<html><head>{{jsonLd}}</head><body>{{slot body}}</body></html>)");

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

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("@type") != std::string::npos);
}

TEST_CASE("generateSite skips jsonLd when disabled") {
  TestDir templatesDirectory;
  writeTextFile(
      templatesDirectory.file("page.html"),
      R"(<html><head>{{jsonLd}}</head><body>{{slot body}}</body></html>)");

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

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("@type") == std::string::npos);
}

TEST_CASE("generateSite exposes custom page fields through the scope chain") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);
  writeTextFile(templatesDirectory.file("card.html"),
                R"(<div>{{name}} by {{author}}</div>)");

  SiteConfig site = minimalSite();
  site.pages[0].values["author"] = "Alice";

  TestDir outputDirectory;

  REQUIRE(generateSite(
      site, requireSnippets(defaultSnippetPaths(templatesDirectory)),
      outputDirectory.path(), ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("Hello by Alice") != std::string::npos);
}

TEST_CASE("generateSite lets generated values win over page fields") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].values["siteTitle"] = "Impostor";

  TestDir outputDirectory;

  REQUIRE(generateSite(
      site, requireSnippets(defaultSnippetPaths(templatesDirectory)),
      outputDirectory.path(), ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("Site - Home") != std::string::npos);
  CHECK(output.find("Impostor") == std::string::npos);
}

TEST_CASE("generateSite escapes a custom jsonLd value when disabled") {
  TestDir templatesDirectory;
  writeTextFile(
      templatesDirectory.file("page.html"),
      R"(<html><head>{{jsonLd}}</head><body>{{slot body}}</body></html>)");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";
  page.values["jsonLd"] = "<script>custom</script>";
  site.pages.push_back(page);

  TestDir outputDirectory;
  std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html")};

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("<script>custom</script>") == std::string::npos);
  CHECK(output.find("&lt;script&gt;custom&lt;/script&gt;") !=
        std::string::npos);
}

TEST_CASE("generateSite overrides a custom jsonLd value when enabled") {
  TestDir templatesDirectory;
  writeTextFile(
      templatesDirectory.file("page.html"),
      R"(<html><head>{{jsonLd}}</head><body>{{slot body}}</body></html>)");

  SiteConfig site;
  site.title = "Site";
  site.jsonLd = true;

  Page page;
  page.path = "index.html";
  page.title = "Home";
  page.values["jsonLd"] = "<script>custom</script>";
  site.pages.push_back(page);

  TestDir outputDirectory;
  std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html")};

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("@type") != std::string::npos);
  CHECK(output.find("custom") == std::string::npos);
}

TEST_CASE("generateSite exposes page date and description to templates") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>[{{date}}][{{description}}]{{slot body}}"
                  "</body></html>)");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";
  page.date = "2026-01-01";
  page.description = "All about home";
  site.pages.push_back(page);

  TestDir outputDirectory;
  std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html")};

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("[2026-01-01][All about home]") != std::string::npos);
}

TEST_CASE("generateSite injects empty date and description when unset") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>[{{date}}][{{description}}]{{slot body}}"
                  "</body></html>)");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";
  site.pages.push_back(page);

  TestDir outputDirectory;
  std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html")};

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("[][]") != std::string::npos);
}

TEST_CASE("generateSite treats false element values as falsy in when blocks") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>{{slot body}}</body></html>)");
  writeTextFile(templatesDirectory.file("badge.html"),
                R"([{{#when visible}}shown{{/when}}])");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element badge;
  badge.snippet = "badge";
  badge.values["visible"] = "false";
  page.elements.push_back(badge);

  Element counter;
  counter.snippet = "badge";
  counter.values["visible"] = "0";
  page.elements.push_back(counter);

  site.pages.push_back(page);

  TestDir outputDirectory;
  std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("badge.html")};

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output == "<html><body>[][]</body></html>");
}

TEST_CASE("buildSiteFrames builds navbar and page frames") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.nav.push_back(NavLink{"Home", "index.html"});

  TestDir outputDirectory;

  const std::expected<SiteFrames, s3g::BuildError> frames =
      buildSiteFrames(site, ensureProseDir(outputDirectory));

  REQUIRE(frames.has_value());

  CHECK(frames->navbar.snippet == "navbar");
  REQUIRE(frames->navbar.slots.contains("navLinks"));
  REQUIRE(frames->navbar.slots.at("navLinks").size() == 1);
  CHECK(frames->navbar.slots.at("navLinks").front().snippet == "link");
  CHECK(frames->navbar.slots.at("navLinks").front().values.at("href") ==
        "index.html");
  CHECK(frames->navbar.slots.at("navLinks").front().values.at("text") ==
        "Home");

  REQUIRE(frames->pages.size() == 1);
  CHECK(frames->pages.front().snippet == "page");
  CHECK(frames->pages.front().values.at("siteTitle") == "Site");
  CHECK(frames->pages.front().values.at("title") == "Home");
  REQUIRE(frames->pages.front().slots.contains("body"));
  REQUIRE(frames->pages.front().slots.at("body").size() == 1);
  CHECK(frames->pages.front().slots.at("body").front().snippet == "card");
  CHECK(frames->pages.front().slots.at("body").front().values.at("name") ==
        "Hello");

  REQUIRE(frames->pages.front().slots.contains("navbar"));
  REQUIRE(frames->pages.front().slots.at("navbar").size() == 1);
}

TEST_CASE("buildSiteFrames propagates prose failures") {
  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  Element element;
  element.snippet = "page";
  element.from = "missing.md";
  page.elements.push_back(element);
  site.pages.push_back(page);

  TestDir proseDirectory;

  const std::expected<SiteFrames, s3g::BuildError> frames =
      buildSiteFrames(site, proseDirectory.path());

  CHECK_FALSE(frames.has_value());
  CHECK(frames.error().formatted().find("failed to build element frame") !=
        std::string::npos);
}

TEST_CASE("generateSite renders element slots and page-shell slots") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>{{slot body}}{{slot banner}}</body></html>)");
  writeTextFile(templatesDirectory.file("card.html"),
                R"(<div>{{name}}{{slot items}}</div>)");
  writeTextFile(templatesDirectory.file("note.html"),
                R"(<p class="note">{{text}}</p>)");
  writeTextFile(templatesDirectory.file("badge.html"),
                R"(<span class="badge">{{label}}|{{pageLabel}}</span>)");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element card;
  card.snippet = "card";
  card.values["name"] = "Card";
  Element note;
  note.snippet = "note";
  note.values["text"] = "inner";
  card.slots["items"].push_back(std::move(note));

  Element badge;
  badge.snippet = "badge";
  badge.values["label"] = "shell";
  page.slots["banner"].push_back(std::move(badge));
  page.elements.push_back(std::move(card));
  site.pages.push_back(std::move(page));

  TestDir outputDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("card.html"),
      templatesDirectory.file("note.html"),
      templatesDirectory.file("badge.html")};

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));

  CHECK(output.find(R"(<div>Card<p class="note">inner</p></div>)") !=
        std::string::npos);
  CHECK(output.find(R"(<span class="badge">shell|</span>)") !=
        std::string::npos);
}

TEST_CASE("generateSite lets page slots override shared slots") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>{{slot body}}{{slot banner}}</body></html>)");
  writeTextFile(templatesDirectory.file("note.html"), R"(<p>{{text}}</p>)");

  SiteConfig site;
  site.title = "Site";

  Page first;
  first.path = "first.html";
  first.title = "First";

  Page second;
  second.path = "second.html";
  second.title = "Second";
  Element sharedNote;
  sharedNote.snippet = "note";
  sharedNote.values["text"] = "shared";
  site.slots["banner"].push_back(sharedNote);

  Element ownNote;
  ownNote.snippet = "note";
  ownNote.values["text"] = "own";
  second.slots["banner"].push_back(ownNote);

  site.pages.push_back(std::move(first));
  site.pages.push_back(std::move(second));

  TestDir outputDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("note.html")};

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string firstPage =
      readTextFile(outputDirectory.file("first.html"));
  CHECK(firstPage.find("<p>shared</p>") != std::string::npos);
  CHECK(firstPage.find("<p>own</p>") == std::string::npos);

  const std::string secondPage =
      readTextFile(outputDirectory.file("second.html"));
  CHECK(secondPage.find("<p>own</p>") != std::string::npos);
  CHECK(secondPage.find("<p>shared</p>") == std::string::npos);
}

TEST_CASE("generateSite renders an unfilled slot as empty") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>A{{slot banner}}B</body></html>)");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";
  site.pages.push_back(std::move(page));

  TestDir outputDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html")};

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("AB") != std::string::npos);
}

TEST_CASE("serializeSiteFrames is deterministic and structured") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.nav.push_back(NavLink{"Home", "index.html"});

  TestDir outputDirectory;

  const std::expected<SiteFrames, s3g::BuildError> frames =
      buildSiteFrames(site, ensureProseDir(outputDirectory));
  REQUIRE(frames.has_value());

  const std::string first = serializeSiteFrames(site, *frames);
  const std::string second = serializeSiteFrames(site, *frames);

  CHECK(first == second);
  CHECK(first.starts_with("site Site\n"));
  CHECK(first.find("page 0 index.html\n") != std::string::npos);
  CHECK(first.find("\nnavbar\n") != std::string::npos);
  CHECK(first.find("href = \"index.html\"\n") != std::string::npos);
}

TEST_CASE("generateSite escapes special characters in element values") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].elements[0].values["name"] = "<b>&\"'</b>";

  TestDir outputDirectory;

  REQUIRE(generateSite(
      site, requireSnippets(defaultSnippetPaths(templatesDirectory)),
      outputDirectory.path(), ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("&lt;b&gt;&amp;&quot;&#39;&lt;/b&gt;") !=
        std::string::npos);
  CHECK(output.find("<b>&\"'</b>") == std::string::npos);
}

TEST_CASE("generateSite escapes special characters in nav values") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.nav.push_back(NavLink{"A & B", "x?y=1&z=<2>"});

  TestDir outputDirectory;

  REQUIRE(generateSite(
      site, requireSnippets(defaultSnippetPaths(templatesDirectory)),
      outputDirectory.path(), ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("A &amp; B") != std::string::npos);
  CHECK(output.find("href=\"x?y=1&amp;z=&lt;2&gt;\"") != std::string::npos);
}

TEST_CASE("generateSite escapes page and site scalar fields") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>[{{siteTitle}}][{{title}}][{{date}}]"
                R"([{{description}}]{{slot body}}</body></html>)");

  SiteConfig site;
  site.title = "Site <&>";

  Page page;
  page.path = "index.html";
  page.title = "Home \"quote\"";
  page.date = "2026-01-01";
  page.description = "a<b>";
  site.pages.push_back(page);

  TestDir outputDirectory;
  std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html")};

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("[Site &lt;&amp;&gt;]") != std::string::npos);
  CHECK(output.find("[Home &quot;quote&quot;]") != std::string::npos);
  CHECK(output.find("[2026-01-01]") != std::string::npos);
  CHECK(output.find("[a&lt;b&gt;]") != std::string::npos);
}

TEST_CASE("generateSite escapes list data and names") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>{{slot body}}</body></html>)");
  writeTextFile(templatesDirectory.file("list.html"),
                R"({{#each posts}}<div>{{name}}:{{title}}</div>{{/each}})");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "list";
  element.lists = std::map<std::string, std::vector<ListEntry>>{
      {"posts", {ListEntry{"<N&", {{"title", "<x>"}}}}}};
  page.elements.push_back(std::move(element));
  site.pages.push_back(std::move(page));

  TestDir outputDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("list.html")};

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("<div>&lt;N&amp;:&lt;x&gt;</div>") != std::string::npos);
  CHECK(output.find("<div><N&:<x></div>") == std::string::npos);
}

TEST_CASE("generateSite escapes a user-authored prose value without from") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>{{slot body}}</body></html>)");
  writeTextFile(templatesDirectory.file("prose.html"), R"({{prose}})");

  SiteConfig site;
  site.title = "Site";

  Page page;
  page.path = "index.html";
  page.title = "Home";

  Element element;
  element.snippet = "prose";
  element.values["prose"] = "<b>raw</b>";
  page.elements.push_back(std::move(element));
  site.pages.push_back(std::move(page));

  TestDir outputDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("prose.html")};

  REQUIRE(generateSite(site, requireSnippets(templates), outputDirectory.path(),
                       ensureProseDir(outputDirectory)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("&lt;b&gt;raw&lt;/b&gt;") != std::string::npos);
  CHECK(output.find("<b>raw</b>") == std::string::npos);
}

TEST_CASE("generateSite rebuilds over an existing rendered page") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.nav.push_back(NavLink{"Home", "index.html"});

  const SnippetSet snippets =
      requireSnippets(defaultSnippetPaths(templatesDirectory));

  TestDir outputDirectory;
  const std::filesystem::path proseDir = ensureProseDir(outputDirectory);

  REQUIRE(generateSite(site, snippets, outputDirectory.path(), proseDir));

  site.pages[0].title = "Renamed";
  REQUIRE(generateSite(site, snippets, outputDirectory.path(), proseDir));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("Site - Renamed") != std::string::npos);
  CHECK(output.find("Site - Home") == std::string::npos);
}

TEST_CASE("framed renderSite matches self-built renderSite") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.nav.push_back(NavLink{"Home", "index.html"});

  const SnippetSet snippets =
      requireSnippets(defaultSnippetPaths(templatesDirectory));

  TestDir outputDirectory;
  const std::filesystem::path proseDir = ensureProseDir(outputDirectory);

  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(site, proseDir);
  REQUIRE(frames.has_value());

  const auto framed = renderSite(site, snippets, proseDir, *frames);
  const auto selfBuilt = renderSite(site, snippets, proseDir);
  REQUIRE(framed.has_value());
  REQUIRE(selfBuilt.has_value());

  REQUIRE(framed->size() == selfBuilt->size());
  for (size_t index = 0; index < framed->size(); ++index) {
    CHECK(framed->at(index).path == selfBuilt->at(index).path);
    CHECK(framed->at(index).html == selfBuilt->at(index).html);
  }
}

TEST_CASE("framed generateSite matches self-built generateSite") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.nav.push_back(NavLink{"Home", "index.html"});

  const SnippetSet snippets =
      requireSnippets(defaultSnippetPaths(templatesDirectory));

  TestDir outputDirectory;
  const std::filesystem::path proseDir = ensureProseDir(outputDirectory);

  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(site, proseDir);
  REQUIRE(frames.has_value());

  REQUIRE(generateSite(site, snippets, outputDirectory.file("first"),
                       proseDir));
  REQUIRE(generateSite(site, snippets, outputDirectory.file("second"),
                       *frames));

  const std::string first =
      readTextFile(outputDirectory.file("first/index.html"));
  const std::string second =
      readTextFile(outputDirectory.file("second/index.html"));

  CHECK(first == second);
}

TEST_CASE("framed generateSite fails like the self-built path") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].path = "index";

  const SnippetSet snippets =
      requireSnippets(defaultSnippetPaths(templatesDirectory));

  TestDir outputDirectory;
  const std::filesystem::path proseDir = ensureProseDir(outputDirectory);

  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(site, proseDir);
  REQUIRE(frames.has_value());

  CHECK_FALSE(generateSite(site, snippets, outputDirectory.file("bad"),
                           proseDir));
  CHECK_FALSE(generateSite(site, snippets, outputDirectory.file("bad2"),
                           *frames));
}
