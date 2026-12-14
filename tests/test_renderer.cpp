// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "TestDir.hpp"
#include "config/content.hpp"
#include "prose/prose.hpp"
#include "render/renderer.hpp"
#include "render/seo.hpp"
#include "config/site.hpp"
#include <doctest/doctest.h>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

using namespace s3g;

namespace {
void writeDefaultSnippets(const TestDir &directory) {
  writeTextFile(
      directory.file("page.html"),
      R"(<html><head><title>{{siteName}} - {{title}}</title></head><body><nav>{{#each nav}}<a href="{{href}}">{{text}}</a>{{/each}}</nav>{{slot body}}</body></html>)");
  writeTextFile(directory.file("card.html"), R"(<div>{{name}}</div>)");
}

std::vector<std::filesystem::path>
defaultSnippetPaths(const TestDir &directory) {
  return {directory.file("page.html"), directory.file("card.html")};
}

SnippetSet requireSnippets(const std::vector<std::filesystem::path> &paths) {
  const std::expected<SnippetSet, s3g::BuildError> snippets =
      loadSnippets(paths);
  REQUIRE(snippets.has_value());
  return *snippets;
}

std::expected<void, BuildError>
renderAndWrite(const SiteConfig &site, const SnippetSet &snippets,
               const std::filesystem::path &outputDirectory,
               const SiteFrames &frames) {
  const std::expected<RenderResult, BuildError> rendered =
      renderSite(site, snippets, frames);
  if (!rendered) {
    return std::unexpected(rendered.error());
  }
  return writeRenderedPages(rendered->pages, outputDirectory);
}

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

std::filesystem::path ensureProseDir(const TestDir &parent) {
  std::filesystem::path proseDir = parent.file("prose");
  std::filesystem::create_directories(proseDir);
  return proseDir;
}

SiteFrames requireFrames(const SiteConfig &site,
                         const std::filesystem::path &proseDir) {
  const std::expected<SiteFrames, s3g::BuildError> frames =
      buildSiteFrames(site, proseDir);
  REQUIRE(frames.has_value());
  return *frames;
}

std::expected<void, BuildError>
renderDefault(const SiteConfig &site, const TestDir &templatesDirectory,
              const TestDir &outputDirectory) {
  return renderAndWrite(
      site, requireSnippets(defaultSnippetPaths(templatesDirectory)),
      outputDirectory.path(),
      requireFrames(site, ensureProseDir(outputDirectory)));
}

std::string renderSinglePage(const TestDir &templatesDirectory,
                             SiteConfig site) {
  TestDir outputDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html")};
  REQUIRE(renderAndWrite(site, requireSnippets(templates),
                         outputDirectory.path(),
                         requireFrames(site, ensureProseDir(outputDirectory))));
  return readTextFile(outputDirectory.file("index.html"));
}

} // namespace

TEST_CASE("generateSite renders a complete page") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.nav.push_back(NavLink{"Home", "index.html"});
  site.nav.push_back(NavLink{"About", "about.html"});

  TestDir outputDirectory;

  REQUIRE(renderDefault(site, templatesDirectory, outputDirectory));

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

  REQUIRE(renderAndWrite(site, requireSnippets(templates), outputDirectory.path(),
                       requireFrames(site, ensureProseDir(outputDirectory))));

  const std::string output = readTextFile(outputDirectory.file("index.html"));

  CHECK(output.find("<li>First</li>") != std::string::npos);
  CHECK(output.find("<li>Second</li>") != std::string::npos);
  CHECK(output.find("List") != std::string::npos);
}

TEST_CASE("generateSite strips unset placeholders") {
  TestDir templatesDirectory;

  writeDefaultSnippets(templatesDirectory);

  writeTextFile(templatesDirectory.file("card.html"),
                R"(<div>{{name}} {{missing}}</div>)");

  TestDir outputDirectory;

  const SiteConfig site = minimalSite();

  REQUIRE(renderDefault(site, templatesDirectory, outputDirectory));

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

  CHECK_FALSE(renderDefault(site, templatesDirectory, outputDirectory));
}

TEST_CASE("generateSite fails on empty page path") {
  TestDir templatesDirectory;

  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].path = "";

  TestDir outputDirectory;

  CHECK_FALSE(renderDefault(site, templatesDirectory, outputDirectory));
}

TEST_CASE("generateSite fails on duplicate page paths") {
  TestDir templatesDirectory;

  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();

  Page copy = site.pages[0];
  site.pages.push_back(copy);

  TestDir outputDirectory;

  CHECK_FALSE(renderDefault(site, templatesDirectory, outputDirectory));
}

TEST_CASE("generateSite writes into nested output directories") {
  TestDir templatesDirectory;

  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].path = "sub/dir/index.html";

  TestDir outputDirectory;

  REQUIRE(renderDefault(site, templatesDirectory, outputDirectory));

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

  const SiteFrames frames = requireFrames(site, proseDir);

  REQUIRE(renderAndWrite(site, snippets, outputDirectory.file("first"), frames));
  REQUIRE(renderAndWrite(site, snippets, outputDirectory.file("second"), frames));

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

TEST_CASE("loadSnippets reports template error line and column") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"), "line1\n{{#when}}");

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html")};

  const std::expected<SnippetSet, s3g::BuildError> snippets =
      loadSnippets(templates);

  REQUIRE_FALSE(snippets.has_value());
  CHECK(snippets.error().line == 2);
  CHECK(snippets.error().column == 1);
  CHECK(snippets.error().formattedWithLocation().find("(2:1)") !=
        std::string::npos);
}

TEST_CASE("generateSite fails on non-html page path") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].path = "index.txt";

  TestDir outputDirectory;

  CHECK_FALSE(renderDefault(site, templatesDirectory, outputDirectory));
}

TEST_CASE("buildSiteFrames prunes data the page cannot reference") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<h1>{{title}}</h1>{{slot body}})");
  writeTextFile(templatesDirectory.file("entry.html"),
                R"(<h2>{{title}}</h2>{{slot body}})");
  writeTextFile(templatesDirectory.file("list.html"),
                R"({{#each posts}}<a>{{title}}</a>{{/each}})");
  TestDir proseDirectory;

  const SnippetSet snippets = requireSnippets(
      {templatesDirectory.file("page.html"),
       templatesDirectory.file("entry.html"),
       templatesDirectory.file("list.html")});

  SiteConfig site;
  site.title = "Site";
  site.nav.push_back(NavLink{"Home", "index.html"});

  Page index;
  index.path = "index.html";
  index.title = "Home";
  index.layout = "page";
  site.pages.push_back(index);

  Page catalog;
  catalog.path = "catalog.html";
  catalog.title = "Catalog";
  catalog.layout = "list";
  site.pages.push_back(catalog);

  for (const std::string &slug : {"one", "two"}) {
    Page entry;
    entry.path = "blog/" + slug + ".html";
    entry.title = slug;
    entry.slug = slug;
    entry.date = "2026-01-01";
    entry.layout = "entry";
    entry.kind = PageKind::CollectionEntry;
    entry.collection = "posts";
    site.pages.push_back(entry);
  }

  Collection posts;
  posts.name = "posts";
  posts.layout = "entry";
  site.collections.push_back(posts);

  const SiteGraph graph{site};
  prose::Cache cache;
  const std::expected<SiteFrames, BuildError> pruned =
      buildSiteFrames(site, proseDirectory.path(), graph, cache, snippets);
  REQUIRE(pruned.has_value());

  // The index layout references neither the collection nor navigation.
  CHECK_FALSE(pruned->pages[0].lists.contains("posts"));
  CHECK_FALSE(pruned->pages[0].lists.contains("nav"));
  CHECK(pruned->pages[0].values.contains("title"));

  // The catalog layout references the collection list.
  CHECK(pruned->pages[1].lists.contains("posts"));

  // Entry layouts do not reference the collection list directly.
  CHECK_FALSE(pruned->pages[2].lists.contains("posts"));
  CHECK_FALSE(pruned->pages[3].lists.contains("posts"));
  CHECK(pruned->pages[2].values.contains("title"));

  const std::expected<SiteFrames, BuildError> full =
      buildSiteFrames(site, proseDirectory.path(), graph);
  REQUIRE(full.has_value());
  CHECK(full->pages[0].lists.contains("posts"));
  CHECK(full->pages[0].lists.contains("nav"));

  const std::expected<RenderResult, BuildError> prunedRendered =
      renderSite(site, snippets, *pruned);
  const std::expected<RenderResult, BuildError> fullRendered =
      renderSite(site, snippets, *full);
  REQUIRE(prunedRendered.has_value());
  REQUIRE(fullRendered.has_value());
  REQUIRE(prunedRendered->pages.size() == fullRendered->pages.size());
  for (size_t i = 0; i < prunedRendered->pages.size(); ++i) {
    CHECK(prunedRendered->pages[i].html == fullRendered->pages[i].html);
  }
}

TEST_CASE("buildSiteFrames keeps referenced lists and slots") {
  TestDir templatesDirectory;
  writeTextFile(
      templatesDirectory.file("entry.html"),
      R"({{title}}|{{#each tags}}{{slug}},{{/each}}|{{#each related}}{{title}},{{/each}}|{{prevPostUrl}}|{{nextPostUrl}}|{{#each nav}}{{text}},{{/each}}|{{slot footer}})");
  writeTextFile(templatesDirectory.file("footer.html"), R"({{siteName}})");
  TestDir proseDirectory;

  const SnippetSet snippets = requireSnippets(
      {templatesDirectory.file("entry.html"),
       templatesDirectory.file("footer.html")});

  SiteConfig site;
  site.title = "Site";
  site.nav.push_back(NavLink{"Home", "index.html"});

  Collection posts;
  posts.name = "posts";
  posts.layout = "entry";
  posts.related = 1;
  site.collections.push_back(posts);

  TaxonomyConfig taxonomy;
  taxonomy.name = "tags";
  taxonomy.collections = {"posts"};
  taxonomy.permalink = "tags/{term}.html";
  site.taxonomies.push_back(taxonomy);

  for (const auto &[slug, date, tag] :
       std::vector<std::tuple<std::string, std::string, std::string>>{
           {"one", "2026-01-01", "cpp"},
           {"two", "2026-01-02", "cpp"},
           {"three", "2026-01-03", "web"}}) {
    Page entry;
    entry.path = "blog/" + slug + ".html";
    entry.title = slug;
    entry.slug = slug;
    entry.date = date;
    entry.layout = "entry";
    entry.kind = PageKind::CollectionEntry;
    entry.collection = "posts";
    entry.tags.push_back(Tag{tag, tag});
    site.pages.push_back(entry);
  }

  Element footer;
  footer.snippet = "footer";
  site.slots["footer"].push_back(footer);

  const SiteGraph graph{site};
  prose::Cache cache;
  const std::expected<SiteFrames, BuildError> pruned =
      buildSiteFrames(site, proseDirectory.path(), graph, cache, snippets);
  REQUIRE(pruned.has_value());
  CHECK(pruned->pages[0].lists.contains("tags"));
  CHECK(pruned->pages[0].lists.contains("related"));
  CHECK(pruned->pages[0].lists.contains("nav"));
  CHECK(pruned->pages[0].slots.contains("footer"));
  CHECK(pruned->pages[1].values.contains("prevPostUrl"));
  CHECK(pruned->pages[1].values.contains("nextPostUrl"));

  const std::expected<SiteFrames, BuildError> full =
      buildSiteFrames(site, proseDirectory.path(), graph);
  REQUIRE(full.has_value());
  const std::expected<RenderResult, BuildError> prunedRendered =
      renderSite(site, snippets, *pruned);
  const std::expected<RenderResult, BuildError> fullRendered =
      renderSite(site, snippets, *full);
  REQUIRE(prunedRendered.has_value());
  REQUIRE(fullRendered.has_value());
  REQUIRE(prunedRendered->pages.size() == fullRendered->pages.size());
  for (size_t i = 0; i < prunedRendered->pages.size(); ++i) {
    CHECK(prunedRendered->pages[i].html == fullRendered->pages[i].html);
  }
}

TEST_CASE("renderSite can discard page html") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);
  TestDir proseDirectory;

  const SiteConfig site = minimalSite();
  std::vector<std::string> visited;
  const std::expected<RenderResult, s3g::BuildError> rendered = renderSite(
      site, requireSnippets(defaultSnippetPaths(templatesDirectory)),
      requireFrames(site, proseDirectory.path()), false,
      [&visited](const RenderedPage &page) {
        visited.push_back(page.path.generic_string());
        CHECK(!page.html.empty());
      });

  REQUIRE(rendered.has_value());
  CHECK(rendered->pages.empty());
  REQUIRE(rendered->events.size() == 1);
  CHECK(visited == std::vector<std::string>{"index.html"});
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

  const std::expected<RenderResult, s3g::BuildError> rendered =
      renderSite(site, requireSnippets(defaultSnippetPaths(templatesDirectory)),
                 requireFrames(site, proseDirectory.path()));

  REQUIRE(rendered.has_value());
  REQUIRE(rendered->pages.size() == 2);
  REQUIRE(rendered->events.size() == 2);

  CHECK(rendered->pages[0].path == "index.html");
  CHECK(rendered->pages[0].html.find("Site - Home") != std::string::npos);
  CHECK(rendered->pages[0].html.find("<a href=\"index.html\">Home</a>") !=
        std::string::npos);
  CHECK(rendered->pages[0].html.find("Hello") != std::string::npos);

  CHECK(rendered->pages[1].path == "about.html");
  CHECK(rendered->pages[1].html.find("Site - About") != std::string::npos);
  CHECK(rendered->pages[1].html.find("About card") != std::string::npos);

  CHECK(std::filesystem::is_empty(outputDirectory.path()));
}

TEST_CASE("generateSite leaves no output directory when rendering fails") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].elements[0].snippet = "ghost";

  TestDir outputDirectory;
  TestDir proseDirectory;

  CHECK_FALSE(renderAndWrite(
      site, requireSnippets(defaultSnippetPaths(templatesDirectory)),
      outputDirectory.path(), requireFrames(site, proseDirectory.path())));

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

  REQUIRE(renderAndWrite(site, requireSnippets(templates), outputDirectory.path(),
                       requireFrames(site, ensureProseDir(outputDirectory))));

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

  REQUIRE(renderAndWrite(site, requireSnippets(templates), outputDirectory.path(),
                       requireFrames(site, proseDirectory.path())));

  const std::string output = readTextFile(outputDirectory.file("index.html"));

  CHECK(output.find("<h1>Hello</h1>") != std::string::npos);
}

TEST_CASE("buildSiteFrames fails on missing prose file") {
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

  const std::expected<SiteFrames, s3g::BuildError> frames =
      buildSiteFrames(site, proseDirectory.path());

  CHECK_FALSE(frames.has_value());
  CHECK(frames.error().formatted().find("failed to parse 'missing.md'") !=
        std::string::npos);
}

TEST_CASE("buildSiteFrames fails when prose path escapes directory") {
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

  const std::expected<SiteFrames, s3g::BuildError> frames =
      buildSiteFrames(site, outputDirectory.path());

  CHECK_FALSE(frames.has_value());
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

  REQUIRE(renderAndWrite(site, requireSnippets(templates), outputDirectory.path(),
                       requireFrames(site, ensureProseDir(outputDirectory))));

  const std::string output = readTextFile(outputDirectory.file("index.html"));

  CHECK(output.find("{{") == std::string::npos);
  CHECK(output.find("prose") == std::string::npos);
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

TEST_CASE("generateSite injects jsonLd only when enabled") {
  TestDir templatesDirectory;
  writeTextFile(
      templatesDirectory.file("page.html"),
      R"(<html><head>{{jsonLd}}</head><body>{{slot body}}</body></html>)");

  for (const bool enabled : {true, false}) {
    SiteConfig site;
    site.title = "Site";
    site.jsonLd = enabled;

    Page page;
    page.path = "index.html";
    page.title = "Home";
    page.date = "2026-01-01";
    site.pages.push_back(page);

    const std::string output = renderSinglePage(templatesDirectory, site);
    CHECK((output.find("@type") != std::string::npos) == enabled);
  }
}
TEST_CASE("generateSite exposes custom page fields through the scope chain") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);
  writeTextFile(templatesDirectory.file("card.html"),
                R"(<div>{{name}} by {{author}}</div>)");

  SiteConfig site = minimalSite();
  site.pages[0].values["author"] = "Alice";

  TestDir outputDirectory;

  REQUIRE(renderDefault(site, templatesDirectory, outputDirectory));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("Hello by Alice") != std::string::npos);
}

TEST_CASE("generateSite lets generated values win over page fields") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].values["siteName"] = "Impostor";

  TestDir outputDirectory;

  REQUIRE(renderDefault(site, templatesDirectory, outputDirectory));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("Site - Home") != std::string::npos);
  CHECK(output.find("Impostor") == std::string::npos);
}

TEST_CASE("generateSite handles a custom jsonLd value by feature flag") {
  TestDir templatesDirectory;
  writeTextFile(
      templatesDirectory.file("page.html"),
      R"(<html><head>{{jsonLd}}</head><body>{{slot body}}</body></html>)");

  for (const bool enabled : {true, false}) {
    SiteConfig site;
    site.title = "Site";
    site.jsonLd = enabled;

    Page page;
    page.path = "index.html";
    page.title = "Home";
    page.values["jsonLd"] = "<script>custom</script>";
    site.pages.push_back(page);

    const std::string output = renderSinglePage(templatesDirectory, site);
    if (enabled) {
      CHECK(output.find("@type") != std::string::npos);
      CHECK(output.find("custom") == std::string::npos);
    } else {
      CHECK(output.find("<script>custom</script>") == std::string::npos);
      CHECK(output.find("&lt;script&gt;custom&lt;/script&gt;") !=
            std::string::npos);
    }
  }
}
TEST_CASE("generateSite injects page date and description") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>[{{date}}][{{description}}]{{slot body}}"
                  "</body></html>)");

  for (const bool described : {true, false}) {
    SiteConfig site;
    site.title = "Site";

    Page page;
    page.path = "index.html";
    page.title = "Home";
    if (described) {
      page.date = "2026-01-01";
      page.description = "All about home";
    }
    site.pages.push_back(page);

    const std::string output = renderSinglePage(templatesDirectory, site);
    CHECK(output.find(described ? "[2026-01-01][All about home]" : "[][]") !=
          std::string::npos);
  }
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

  REQUIRE(renderAndWrite(site, requireSnippets(templates), outputDirectory.path(),
                       requireFrames(site, ensureProseDir(outputDirectory))));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output == "<html><body>[][]</body></html>");
}

TEST_CASE("buildSiteFrames builds nav-list and page frames") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.nav.push_back(NavLink{"Home", "index.html"});

  TestDir outputDirectory;

  const std::expected<SiteFrames, s3g::BuildError> frames =
      buildSiteFrames(site, ensureProseDir(outputDirectory));

  REQUIRE(frames.has_value());

  REQUIRE(frames->pages.size() == 1);
  CHECK(frames->pages.front().snippet == "page");
  CHECK(frames->pages.front().values.at("siteName") == "Site");
  CHECK(frames->pages.front().values.at("title") == "Home");
  REQUIRE(frames->pages.front().lists.contains("nav"));
  REQUIRE(frames->pages.front().lists.at("nav").size() == 1);
  CHECK(frames->pages.front().lists.at("nav").front().snippet == "link");
  CHECK(frames->pages.front().lists.at("nav").front().values.at("href") ==
        "index.html");
  CHECK(frames->pages.front().lists.at("nav").front().values.at("text") ==
        "Home");
  REQUIRE(frames->pages.front().slots.contains("body"));
  REQUIRE(frames->pages.front().slots.at("body").size() == 1);
  CHECK(frames->pages.front().slots.at("body").front().snippet == "card");
  CHECK(frames->pages.front().slots.at("body").front().values.at("name") ==
        "Hello");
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

  REQUIRE(renderAndWrite(site, requireSnippets(templates), outputDirectory.path(),
                       requireFrames(site, ensureProseDir(outputDirectory))));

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

  REQUIRE(renderAndWrite(site, requireSnippets(templates), outputDirectory.path(),
                       requireFrames(site, ensureProseDir(outputDirectory))));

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

  REQUIRE(renderAndWrite(site, requireSnippets(templates), outputDirectory.path(),
                       requireFrames(site, ensureProseDir(outputDirectory))));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("AB") != std::string::npos);
}

TEST_CASE("generateSite escapes special characters in element values") {
  TestDir templatesDirectory;
  writeDefaultSnippets(templatesDirectory);

  SiteConfig site = minimalSite();
  site.pages[0].elements[0].values["name"] = "<b>&\"'</b>";

  TestDir outputDirectory;

  REQUIRE(renderDefault(site, templatesDirectory, outputDirectory));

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

  REQUIRE(renderDefault(site, templatesDirectory, outputDirectory));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("A &amp; B") != std::string::npos);
  CHECK(output.find("href=\"x?y=1&amp;z=&lt;2&gt;\"") != std::string::npos);
}

TEST_CASE("generateSite escapes page and site scalar fields") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html><body>[{{siteName}}][{{title}}][{{date}}]"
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

  REQUIRE(renderAndWrite(site, requireSnippets(templates), outputDirectory.path(),
                       requireFrames(site, ensureProseDir(outputDirectory))));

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

  REQUIRE(renderAndWrite(site, requireSnippets(templates), outputDirectory.path(),
                       requireFrames(site, ensureProseDir(outputDirectory))));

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

  REQUIRE(renderAndWrite(site, requireSnippets(templates), outputDirectory.path(),
                       requireFrames(site, ensureProseDir(outputDirectory))));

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
  const SiteFrames frames = requireFrames(site, proseDir);

  REQUIRE(renderAndWrite(site, snippets, outputDirectory.path(), frames));

  site.pages[0].title = "Renamed";
  REQUIRE(renderAndWrite(site, snippets, outputDirectory.path(),
                       requireFrames(site, proseDir)));

  const std::string output = readTextFile(outputDirectory.file("index.html"));
  CHECK(output.find("Site - Renamed") != std::string::npos);
  CHECK(output.find("Site - Home") == std::string::npos);
}

namespace {

CollectionEntry noteEntry(std::string slug, std::string date,
                          std::string title,
                          std::vector<std::string> tags = {}) {
  CollectionEntry entry;
  entry.slug = std::move(slug);
  entry.title = std::move(title);
  entry.date = std::move(date);
  entry.description = "Description of " + entry.title;
  entry.tags = std::move(tags);
  Element note;
  note.snippet = "note";
  note.values["text"] = entry.title;
  entry.elements.push_back(std::move(note));
  return entry;
}

Collection noteCollection(bool dateDesc = false) {
  Collection collection;
  collection.name = "posts";
  collection.bodySnippet = "note";
  collection.permalink = "blog/{slug}.html";
  if (dateDesc) {
    collection.sort = CollectionSort::DateDesc;
  }
  return collection;
}

} // namespace

TEST_CASE("renderSite selects each page's layout") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(PAGE {{slot body}})");
  writeTextFile(templatesDirectory.file("post.html"),
                R"(POST {{slot body}})");
  writeTextFile(templatesDirectory.file("note.html"), R"(<p>{{text}}</p>)");

  SiteConfig site;
  site.title = "Blog";

  Page index;
  index.path = "index.html";
  index.title = "Home";
  site.pages.push_back(index);

  Collection collection = noteCollection();
  collection.entries.push_back(
      noteEntry("hello", "2026-11-01", "Hello"));
  site.collections.push_back(collection);

  CollectionEntry postEntry = noteEntry("post", "2026-11-02", "A post");
  postEntry.layout = "post";
  site.collections[0].entries.push_back(std::move(postEntry));

  const std::expected<void, BuildError> expanded =
      expandCollections(site, false);
  REQUIRE(expanded.has_value());

  TestDir outputDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("post.html"),
      templatesDirectory.file("note.html")};

  REQUIRE(renderAndWrite(
      site, requireSnippets(templates), outputDirectory.path(),
      requireFrames(site, ensureProseDir(outputDirectory))));

  const std::string home =
      readTextFile(outputDirectory.file("index.html"));
  const std::string post =
      readTextFile(outputDirectory.file("blog/post.html"));
  CHECK(home.starts_with("PAGE "));
  CHECK(post.starts_with("POST "));
  CHECK(post.find("<p>A post</p>") != std::string::npos);
}

TEST_CASE("renderSite reports a missing layout with the page path") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(PAGE {{slot body}})");

  SiteConfig site;
  site.title = "Blog";

  Page index;
  index.path = "index.html";
  index.title = "Home";
  index.layout = "ghost";
  site.pages.push_back(index);

  TestDir proseDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html")};
  const std::expected<RenderResult, BuildError> rendered =
      renderSite(site, requireSnippets(templates),
                 requireFrames(site, proseDirectory.path()));

  REQUIRE_FALSE(rendered.has_value());
  CHECK(rendered.error().formatted().find("page 'index.html'") !=
        std::string::npos);
  CHECK(rendered.error().formatted().find("unknown layout snippet 'ghost'") !=
        std::string::npos);
}

TEST_CASE("renderSite injects sorted collection lists with relative URLs") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html>{{slot body}}</html>)");
  writeTextFile(templatesDirectory.file("list.html"),
                R"(<ul>{{#each posts}}<li><a href="{{url}}">{{title}}</a>"
                  R"(<time datetime="{{dateIso}}">{{dateDisplay}}</time>)"
                  R"({{#each tags}}[{{slug}}:{{name}}]{{/each}}</li>{{/each}}</ul>)");
  writeTextFile(templatesDirectory.file("note.html"), R"(<p>{{text}}</p>)");

  SiteConfig site;
  site.title = "Blog";
  site.dateFormat = "{year}/{month}/{day}";

  Page index;
  index.path = "index.html";
  index.title = "Home";
  Element list;
  list.snippet = "list";
  index.elements.push_back(std::move(list));
  site.pages.push_back(index);

  Collection collection = noteCollection(true);
  collection.entries.push_back(
      noteEntry("first", "2026-11-01", "First", {"Cpp"}));
  collection.entries.push_back(
      noteEntry("second", "2026-11-02", "Second", {"Static Sites", "cpp"}));
  site.collections.push_back(collection);

  REQUIRE(expandCollections(site, false).has_value());

  TestDir outputDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("list.html"),
      templatesDirectory.file("note.html")};

  REQUIRE(renderAndWrite(
      site, requireSnippets(templates), outputDirectory.path(),
      requireFrames(site, ensureProseDir(outputDirectory))));

  const std::string output =
      readTextFile(outputDirectory.file("index.html"));

  const size_t second = output.find("Second");
  const size_t first = output.find("First");
  REQUIRE(second != std::string::npos);
  REQUIRE(first != std::string::npos);
  CHECK(second < first);

  CHECK(output.find(R"(<a href="blog/second.html">Second</a>)") !=
        std::string::npos);
  CHECK(output.find(R"(<time datetime="2026-11-02">2026/11/02</time>)") !=
        std::string::npos);
  CHECK(output.find("[static-sites:Static Sites]") != std::string::npos);
  CHECK(output.find("[cpp:Cpp]") != std::string::npos);
}

TEST_CASE("renderSite exposes page tags and formatted dates on a post") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"(<html>{{slot body}}</html>)");
  writeTextFile(templatesDirectory.file("post.html"),
                R"(<article><h1>{{title}}</h1><time datetime="{{dateIso}}">)"
                  R"({{dateDisplay}}</time>{{#each tags}}<a href="tags/{{slug}}.html">)"
                  R"({{name}}</a>{{/each}}{{slot body}}</article>)");
  writeTextFile(templatesDirectory.file("note.html"), R"(<p>{{text}}</p>)");

  SiteConfig site;
  site.title = "Blog";
  site.dateFormat = "{weekdayName}, {day} {monthName} {year}";

  Page index;
  index.path = "index.html";
  index.title = "Home";
  site.pages.push_back(index);

  Collection collection = noteCollection();
  CollectionEntry entry =
      noteEntry("hello", "2026-11-01", "Hello, world", {"Static Sites"});
  entry.layout = "post";
  collection.entries.push_back(std::move(entry));
  site.collections.push_back(collection);

  REQUIRE(expandCollections(site, false).has_value());

  TestDir outputDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("post.html"),
      templatesDirectory.file("note.html")};

  REQUIRE(renderAndWrite(
      site, requireSnippets(templates), outputDirectory.path(),
      requireFrames(site, ensureProseDir(outputDirectory))));

  const std::string output =
      readTextFile(outputDirectory.file("blog/hello.html"));
  CHECK(output.find(R"(<time datetime="2026-11-01">Sunday, 01 November 2026</time>)") !=
        std::string::npos);
  CHECK(output.find(R"(<a href="tags/static-sites.html">Static Sites</a>)") !=
        std::string::npos);
}

TEST_CASE("renderSite injects canonical URLs only when the site URL is set") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"([{{siteUrl}}]|[{{canonicalUrl}}]|[{{language}}])");

  SiteConfig site;
  site.title = "Blog";
  site.language = "de";

  Page index;
  index.path = "blog/index.html";
  index.title = "Home";
  site.pages.push_back(index);

  TestDir proseDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html")};
  const SnippetSet snippets = requireSnippets(templates);

  const std::expected<RenderResult, BuildError> withoutUrl =
      renderSite(site, snippets, requireFrames(site, proseDirectory.path()));
  REQUIRE(withoutUrl.has_value());
  CHECK(withoutUrl->pages[0].html == "[]|[]|[de]");

  site.url = "https://example.com/";
  const std::expected<RenderResult, BuildError> withUrl =
      renderSite(site, snippets, requireFrames(site, proseDirectory.path()));
  REQUIRE(withUrl.has_value());
  CHECK(withUrl->pages[0].html ==
        "[https://example.com]|[https://example.com/blog/index.html]|[de]");
}

TEST_CASE("renderSite applies summary and author precedence") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"),
                R"({{summary}}|{{author}})");

  for (const bool explicitValues : {true, false}) {
    SiteConfig site;
    site.title = "Blog";
    site.author = "Site Author";

    Page index;
    index.path = "index.html";
    index.title = "Home";
    index.description = "Page description";
    if (explicitValues) {
      index.values["summary"] = "Custom summary";
      index.values["author"] = "Alice";
    }
    site.pages.push_back(index);

    TestDir proseDirectory;
    const std::vector<std::filesystem::path> templates = {
        templatesDirectory.file("page.html")};
    const std::expected<RenderResult, BuildError> rendered =
        renderSite(site, requireSnippets(templates),
                   requireFrames(site, proseDirectory.path()));

    REQUIRE(rendered.has_value());
    CHECK(rendered->pages[0].html ==
          (explicitValues ? "Custom summary|Alice"
                          : "Page description|Site Author"));
  }
}

namespace {

SiteConfig expandedBlogSite() {
  SiteConfig site;
  site.title = "Blog";
  site.dateFormat = "{year}/{month}/{day}";

  Page index;
  index.path = "index.html";
  index.title = "Home";
  site.pages.push_back(index);

  Collection collection = noteCollection(true);
  collection.related = 2;
  collection.paginate = PaginationConfig{
      .pageSize = 2,
      .firstPath = "blog/index.html",
      .permalink = "blog/page/{page}.html",
      .layout = "list",
      .title = "Page {page} of {totalPages}",
      .description = "Posts page {page}.",
  };
  collection.entries.push_back(
      noteEntry("one", "2026-11-01", "One", {"Alpha", "beta"}));
  collection.entries.push_back(
      noteEntry("two", "2026-11-02", "Two", {"alpha"}));
  collection.entries.push_back(
      noteEntry("three", "2026-11-03", "Three", {"beta", "gamma"}));
  for (CollectionEntry &entry : collection.entries) {
    entry.layout = "post";
  }
  site.collections.push_back(collection);

  site.taxonomies.push_back(TaxonomyConfig{
      .name = "tags",
      .collections = {"posts"},
      .permalink = "tags/{term}.html",
      .layout = "tag",
      .title = "Posts tagged {term}",
      .description = "All posts tagged {term}.",
  });
  return site;
}

std::expected<RenderResult, BuildError>
renderExpandedSite(SiteConfig site,
                 const std::vector<std::filesystem::path> &templates) {
  const std::expected<void, BuildError> collections =
      expandCollections(site, false);
  if (!collections) {
    return std::unexpected(collections.error());
  }
  const std::expected<void, BuildError> taxonomies = expandTaxonomies(site);
  if (!taxonomies) {
    return std::unexpected(taxonomies.error());
  }
  const std::expected<void, BuildError> pagination = expandPagination(site);
  if (!pagination) {
    return std::unexpected(pagination.error());
  }
  TestDir proseDirectory;
  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(site, proseDirectory.path());
  if (!frames) {
    return std::unexpected(frames.error());
  }
  return renderSite(site, requireSnippets(templates), *frames);
}

const RenderedPage *findRendered(const RenderResult &rendered,
                                 std::string_view path) {
  for (const RenderedPage &page : rendered.pages) {
    if (page.path.generic_string() == path) {
      return &page;
    }
  }
  return nullptr;
}

} // namespace

TEST_CASE("renderSite links post tags to taxonomy term pages") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"), R"(PAGE)");
  writeTextFile(templatesDirectory.file("note.html"), R"(<p>{{text}}</p>)");
  writeTextFile(templatesDirectory.file("post.html"),
                R"(POST {{#each tags}}<a href="{{url}}">{{name}}</a>{{/each}})");
  writeTextFile(templatesDirectory.file("list.html"), R"(LIST)");
  writeTextFile(templatesDirectory.file("tag.html"), R"(TAG)");

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("note.html"),
      templatesDirectory.file("post.html"),
      templatesDirectory.file("list.html"),
      templatesDirectory.file("tag.html")};

  const std::expected<RenderResult, BuildError> rendered =
      renderExpandedSite(expandedBlogSite(), templates);
  REQUIRE(rendered.has_value());

  const RenderedPage *one = findRendered(*rendered, "blog/one.html");
  REQUIRE(one != nullptr);
  CHECK(one->html.find(R"(<a href="../tags/alpha.html">Alpha</a>)") !=
        std::string::npos);
  CHECK(one->html.find(R"(<a href="../tags/beta.html">beta</a>)") !=
        std::string::npos);
}

TEST_CASE("renderSite leaves tag URLs empty without a taxonomy") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"), R"(PAGE)");
  writeTextFile(templatesDirectory.file("note.html"), R"(<p>{{text}}</p>)");
  writeTextFile(templatesDirectory.file("post.html"),
                R"([{{#each tags}}{{url}}{{/each}}])");

  SiteConfig site;
  site.title = "Blog";
  Page index;
  index.path = "index.html";
  index.title = "Home";
  site.pages.push_back(index);
  Collection collection = noteCollection();
  CollectionEntry entry = noteEntry("one", "2026-11-01", "One", {"Alpha"});
  entry.layout = "post";
  collection.entries.push_back(std::move(entry));
  site.collections.push_back(collection);
  REQUIRE(expandCollections(site, false).has_value());

  TestDir proseDirectory;
  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("note.html"),
      templatesDirectory.file("post.html")};
  const std::expected<RenderResult, BuildError> rendered =
      renderSite(site, requireSnippets(templates),
                 requireFrames(site, proseDirectory.path()));
  REQUIRE(rendered.has_value());
  const RenderedPage *post = findRendered(*rendered, "blog/one.html");
  REQUIRE(post != nullptr);
  CHECK(post->html == "[]");
}

TEST_CASE("renderSite exposes term values and ordered entries") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"), R"(PAGE)");
  writeTextFile(templatesDirectory.file("note.html"), R"(<p>{{text}}</p>)");
  writeTextFile(templatesDirectory.file("post.html"), R"(POST)");
  writeTextFile(templatesDirectory.file("list.html"), R"(LIST)");
  writeTextFile(
      templatesDirectory.file("tag.html"),
      R"({{taxonomy}}|{{term}}|{{termSlug}}|{{termUrl}}|)"
      R"({{#each entries}}[{{title}}@{{url}}]{{/each}}|)"
      R"({{#each tags}}PAGE-TAG{{/each}})");

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("note.html"),
      templatesDirectory.file("post.html"),
      templatesDirectory.file("list.html"),
      templatesDirectory.file("tag.html")};

  const std::expected<RenderResult, BuildError> rendered =
      renderExpandedSite(expandedBlogSite(), templates);
  REQUIRE(rendered.has_value());

  const RenderedPage *alpha = findRendered(*rendered, "tags/alpha.html");
  REQUIRE(alpha != nullptr);
  CHECK(alpha->html ==
        "tags|Alpha|alpha|alpha.html|[Two@../blog/two.html]"
        "[One@../blog/one.html]|");

  const RenderedPage *gamma = findRendered(*rendered, "tags/gamma.html");
  REQUIRE(gamma != nullptr);
  CHECK(gamma->html.find("[Three@../blog/three.html]") != std::string::npos);
}

TEST_CASE("renderSite slices collection lists and links pagination pages") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"), R"(PAGE)");
  writeTextFile(templatesDirectory.file("note.html"), R"(<p>{{text}}</p>)");
  writeTextFile(templatesDirectory.file("post.html"), R"(POST)");
  writeTextFile(templatesDirectory.file("tag.html"), R"(TAG)");
  writeTextFile(
      templatesDirectory.file("list.html"),
      R"({{#each posts}}[{{title}}]{{else}}EMPTY{{/each}}|)"
      R"({{pageNumber}}/{{totalPages}}|prev={{prevPageUrl}}|)"
      R"(next={{nextPageUrl}}|first={{firstPageUrl}}|last={{lastPageUrl}})");

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("note.html"),
      templatesDirectory.file("post.html"),
      templatesDirectory.file("tag.html"),
      templatesDirectory.file("list.html")};

  const std::expected<RenderResult, BuildError> rendered =
      renderExpandedSite(expandedBlogSite(), templates);
  REQUIRE(rendered.has_value());

  const RenderedPage *first = findRendered(*rendered, "blog/index.html");
  REQUIRE(first != nullptr);
  CHECK(first->html == "[Three][Two]|1/2|prev=|next=page/2.html|"
                       "first=index.html|last=page/2.html");

  const RenderedPage *second = findRendered(*rendered, "blog/page/2.html");
  REQUIRE(second != nullptr);
  CHECK(second->html == "[One]|2/2|prev=../index.html|next=|"
                        "first=../index.html|last=2.html");
}

TEST_CASE("renderSite injects previous and next post links") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"), R"(PAGE)");
  writeTextFile(templatesDirectory.file("note.html"), R"(<p>{{text}}</p>)");
  writeTextFile(templatesDirectory.file("list.html"), R"(LIST)");
  writeTextFile(templatesDirectory.file("tag.html"), R"(TAG)");
  writeTextFile(
      templatesDirectory.file("post.html"),
      R"({{title}}|{{#when prevPostUrl}}prev={{prevPostTitle}}@{{prevPostUrl}}{{else}}prev={{/when}}|)"
      R"({{#when nextPostUrl}}next={{nextPostTitle}}@{{nextPostUrl}}{{else}}next={{/when}})");

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("note.html"),
      templatesDirectory.file("list.html"),
      templatesDirectory.file("tag.html"),
      templatesDirectory.file("post.html")};

  const std::expected<RenderResult, BuildError> rendered =
      renderExpandedSite(expandedBlogSite(), templates);
  REQUIRE(rendered.has_value());

  const RenderedPage *newest = findRendered(*rendered, "blog/three.html");
  REQUIRE(newest != nullptr);
  CHECK(newest->html == "Three|prev=|next=Two@two.html");

  const RenderedPage *middle = findRendered(*rendered, "blog/two.html");
  REQUIRE(middle != nullptr);
  CHECK(middle->html == "Two|prev=Three@three.html|next=One@one.html");

  const RenderedPage *oldest = findRendered(*rendered, "blog/one.html");
  REQUIRE(oldest != nullptr);
  CHECK(oldest->html == "One|prev=Two@two.html|next=");
}

TEST_CASE("renderSite injects ranked related posts") {
  TestDir templatesDirectory;
  writeTextFile(templatesDirectory.file("page.html"), R"(PAGE)");
  writeTextFile(templatesDirectory.file("note.html"), R"(<p>{{text}}</p>)");
  writeTextFile(templatesDirectory.file("post.html"),
                R"({{#each related}}[{{title}}|{{sharedTagCount}}|{{url}}]{{else}}NONE{{/each}})");
  writeTextFile(templatesDirectory.file("list.html"), R"(LIST)");
  writeTextFile(templatesDirectory.file("tag.html"), R"(TAG)");

  const std::vector<std::filesystem::path> templates = {
      templatesDirectory.file("page.html"),
      templatesDirectory.file("note.html"),
      templatesDirectory.file("list.html"),
      templatesDirectory.file("tag.html"),
      templatesDirectory.file("post.html")};

  const std::expected<RenderResult, BuildError> rendered =
      renderExpandedSite(expandedBlogSite(), templates);
  REQUIRE(rendered.has_value());

  const RenderedPage *one = findRendered(*rendered, "blog/one.html");
  REQUIRE(one != nullptr);
  CHECK(one->html == "[Three|1|three.html][Two|1|two.html]");

  const RenderedPage *three = findRendered(*rendered, "blog/three.html");
  REQUIRE(three != nullptr);
  CHECK(three->html == "[One|1|one.html]");
}

TEST_CASE("renderSite exposes page-relative nav and static URLs") {
  TestDir templatesDirectory;
  writeTextFile(
      templatesDirectory.file("page.html"),
      R"(<html><head><link rel="stylesheet" href="{{rootPrefix}}style.css"></head><body><nav>{{#each nav}}<a href="{{url}}">{{text}}</a>{{/each}}</nav>{{slot body}}</body></html>)");
  TestDir proseDirectory;

  SiteConfig site;
  site.title = "Site";
  site.nav.push_back(NavLink{"Home", "index.html"});
  site.nav.push_back(NavLink{"External", "https://example.com/docs"});

  Page index;
  index.path = "index.html";
  index.title = "Home";
  index.layout = "page";
  site.pages.push_back(index);

  Page nested;
  nested.path = "blog/post.html";
  nested.title = "Post";
  nested.layout = "page";
  site.pages.push_back(nested);

  const SnippetSet snippets =
      requireSnippets({templatesDirectory.file("page.html")});
  const std::expected<RenderResult, BuildError> rendered =
      renderSite(site, snippets,
                 requireFrames(site, proseDirectory.path()));
  REQUIRE(rendered.has_value());
  REQUIRE(rendered->pages.size() == 2);

  const std::string &root = rendered->pages[0].html;
  CHECK(root.find(R"(href="style.css")") != std::string::npos);
  CHECK(root.find(R"(<a href="index.html">Home</a>)") != std::string::npos);
  CHECK(root.find(R"(<a href="https://example.com/docs">External</a>)") !=
        std::string::npos);

  const std::string &nestedHtml = rendered->pages[1].html;
  CHECK(nestedHtml.find(R"(href="../style.css")") != std::string::npos);
  CHECK(nestedHtml.find(R"(<a href="../index.html">Home</a>)") !=
        std::string::npos);
  CHECK(nestedHtml.find(
            R"(<a href="https://example.com/docs">External</a>)") !=
        std::string::npos);
}
