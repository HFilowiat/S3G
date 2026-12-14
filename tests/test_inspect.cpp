// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "app/inspect.hpp"
#include "config/graph.hpp"
#include "config/site.hpp"
#include <doctest/doctest.h>
#include <string>
#include <utility>
#include <vector>

using namespace s3g;

namespace {

Page makeEntry(std::string path, std::string title, std::string slug,
               std::string date, std::vector<Tag> tags = {}) {
  Page page;
  page.path = std::move(path);
  page.title = std::move(title);
  page.slug = std::move(slug);
  page.date = std::move(date);
  page.description = "Description for " + page.title;
  page.layout = "entry";
  page.kind = PageKind::CollectionEntry;
  page.collection = "posts";
  page.tags = std::move(tags);
  return page;
}

SiteConfig makeSite() {
  SiteConfig site;
  site.title = "Site";
  site.url = "https://example.com";
  site.feed = FeedConfig{};
  site.sitemap = SitemapConfig{};

  Collection posts;
  posts.name = "posts";
  posts.layout = "entry";
  posts.sort = CollectionSort::DateDesc;
  posts.related = 2;
  site.collections.push_back(posts);

  TaxonomyConfig tags;
  tags.name = "tags";
  tags.collections = {"posts"};
  tags.permalink = "tags/{term}.html";
  site.taxonomies.push_back(tags);

  Page index;
  index.path = "index.html";
  index.title = "Home";
  index.description = "Home page";
  index.date = "2026-01-01";
  index.layout = "page";
  site.pages.push_back(index);

  site.pages.push_back(makeEntry("blog/one.html", "One", "one", "2026-01-01",
                                 {Tag{"C++", "cpp"}}));
  site.pages.push_back(makeEntry("blog/two.html", "Two", "two", "2026-02-01",
                                 {Tag{"C++", "cpp"}, Tag{"web", "web"}}));
  site.pages.push_back(makeEntry("blog/three.html", "Three", "three",
                                 "2026-03-01", {Tag{"web", "web"}}));

  Element body;
  body.snippet = "paragraph";
  body.from = "one.md";
  site.pages[1].elements.push_back(body);

  Element note;
  note.snippet = "note";
  note.from = "aside.md";
  site.pages[1].slots["aside"].push_back(note);

  Element footer;
  footer.snippet = "footer";
  footer.from = "footer.md";
  site.slots["footer"].push_back(footer);

  Page cpp;
  cpp.path = "tags/cpp.html";
  cpp.title = "C++";
  cpp.layout = "tag";
  cpp.kind = PageKind::TaxonomyTerm;
  cpp.taxonomy = "tags";
  cpp.term = "C++";
  cpp.termSlug = "cpp";
  site.pages.push_back(cpp);

  Page web;
  web.path = "tags/web.html";
  web.title = "web";
  web.layout = "tag";
  web.kind = PageKind::TaxonomyTerm;
  web.taxonomy = "tags";
  web.term = "web";
  web.termSlug = "web";
  site.pages.push_back(web);
  return site;
}

} // namespace

TEST_CASE("formatGraphJson exposes pages and relationships") {
  const SiteConfig site = makeSite();
  const SiteGraph graph{site};

  const std::string json = formatGraphJson(site, graph);
  CHECK(json == formatGraphJson(site, graph));
  CHECK(json.find(R"("path": "blog/one.html")") != std::string::npos);
  CHECK(json.find(R"("kind": "collectionEntry")") != std::string::npos);
  CHECK(json.find(R"("name": "C++", "slug": "cpp")") != std::string::npos);
  CHECK(json.find(R"("previous": "blog/two.html")") != std::string::npos);
  CHECK(json.find(R"("next": null)") != std::string::npos);
  CHECK(json.find(R"("name": "posts")") != std::string::npos);
  CHECK(json.find(
            R"("pages": ["blog/three.html", "blog/two.html", "blog/one.html"])") !=
        std::string::npos);
  CHECK(json.find(R"("name": "tags")") != std::string::npos);
  CHECK(json.find(R"("slug": "cpp")") != std::string::npos);
  CHECK(json.find(R"("path": "tags/cpp.html")") != std::string::npos);
  CHECK(json.find(R"("shared": {"snippets": ["footer"], "prose": ["footer.md"]})") !=
        std::string::npos);
  CHECK(json.find(R"("snippets": ["entry", "note", "paragraph"])") !=
        std::string::npos);
  CHECK(json.find(R"("prose": ["aside.md", "one.md"])") != std::string::npos);
}

TEST_CASE("formatExplain describes an entry") {
  const SiteConfig site = makeSite();
  const SiteGraph graph{site};

  const std::expected<std::string, BuildError> explanation =
      formatExplain(graph, "blog/one.html");
  REQUIRE(explanation.has_value());
  CHECK(explanation->find("page: blog/one.html") != std::string::npos);
  CHECK(explanation->find("kind: collectionEntry") != std::string::npos);
  CHECK(explanation->find("collection: posts") != std::string::npos);
  CHECK(explanation->find("collection position: 3 of 3") !=
        std::string::npos);
  CHECK(explanation->find("previous: blog/two.html") != std::string::npos);
  CHECK(explanation->find("next: (none)") != std::string::npos);
  CHECK(explanation->find("related:\n  blog/two.html (1 shared tag)") !=
        std::string::npos);
  CHECK(explanation->find("taxonomy terms:\n  cpp -> tags/cpp.html") !=
        std::string::npos);
  CHECK(explanation->find("snippets:\n  entry\n  note\n  paragraph") !=
        std::string::npos);
  CHECK(explanation->find("prose:\n  aside.md\n  one.md") !=
        std::string::npos);
  CHECK(explanation->find("shared snippets:\n  footer") != std::string::npos);
  CHECK(explanation->find("shared prose:\n  footer.md") != std::string::npos);
  CHECK(explanation->find("output: blog/one.html") != std::string::npos);
  CHECK(explanation->find("feed entry: yes") != std::string::npos);
  CHECK(explanation->find("sitemap entry: yes") != std::string::npos);
}

TEST_CASE("formatExplain handles standalone pages and unknown paths") {
  const SiteConfig site = makeSite();
  const SiteGraph graph{site};

  const std::expected<std::string, BuildError> standalone =
      formatExplain(graph, "./index.html");
  REQUIRE(standalone.has_value());
  CHECK(standalone->find("page: index.html") != std::string::npos);
  CHECK(standalone->find("kind: standalone") != std::string::npos);
  CHECK(standalone->find("collection position:") == std::string::npos);
  CHECK(standalone->find("related:") == std::string::npos);

  const std::expected<std::string, BuildError> missing =
      formatExplain(graph, "missing.html");
  REQUIRE_FALSE(missing.has_value());
  CHECK(missing.error().formatted().find("unknown page 'missing.html'") !=
        std::string::npos);
}
