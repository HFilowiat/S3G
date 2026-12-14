// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "config/graph.hpp"
#include "config/content.hpp"
#include "config/site.hpp"
#include "core/filesystem.hpp"
#include <doctest/doctest.h>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace s3g;

namespace {

Page makeEntry(std::string path, std::string title, std::string collection,
               std::string date, std::string tagSlug = {}) {
  Page page;
  page.path = std::move(path);
  page.title = std::move(title);
  page.collection = std::move(collection);
  page.date = std::move(date);
  page.kind = PageKind::CollectionEntry;
  if (!tagSlug.empty()) {
    page.tags.push_back(Tag{tagSlug, tagSlug});
  }
  return page;
}

Page makePage(std::string path, std::string title = "Home") {
  Page page;
  page.path = std::move(path);
  page.title = std::move(title);
  return page;
}

} // namespace

TEST_CASE("SiteGraph indexes page and generated output paths") {
  SiteConfig site;
  site.pages.push_back(makePage("index.html"));
  site.pages.push_back(makePage("blog/hello.html"));
  site.feed = FeedConfig{};
  site.sitemap = SitemapConfig{};

  const SiteGraph graph{site};

  CHECK(graph.page("index.html") != nullptr);
  CHECK(graph.page("./index.html") != nullptr);
  CHECK(graph.page("missing.html") == nullptr);
  REQUIRE(graph.pagePaths().size() == 2);
  CHECK(graph.pagePaths().contains("index.html"));
  CHECK(graph.pagePaths().contains("blog/hello.html"));
  REQUIRE(graph.outputPaths().size() == 4);
  CHECK(graph.outputPaths().contains("feed.xml"));
  CHECK(graph.outputPaths().contains("sitemap.xml"));
}

TEST_CASE("SiteGraph exposes collections in configured sort order") {
  SiteConfig site;
  Collection posts;
  posts.name = "posts";
  posts.sort = CollectionSort::DateDesc;
  site.collections.push_back(posts);
  site.pages.push_back(makeEntry("blog/old.html", "Old", "posts", "2024-01-01"));
  site.pages.push_back(makeEntry("blog/new.html", "New", "posts", "2025-01-01"));
  site.pages.push_back(makeEntry("blog/mid.html", "Mid", "posts", "2024-06-01"));

  const SiteGraph graph{site};

  REQUIRE(graph.collection("posts") != nullptr);
  CHECK(graph.collection("missing") == nullptr);
  const std::vector<const Page *> &pages = graph.collectionPages("posts");
  REQUIRE(pages.size() == 3);
  CHECK(pages[0]->path == "blog/new.html");
  CHECK(pages[1]->path == "blog/mid.html");
  CHECK(pages[2]->path == "blog/old.html");
  CHECK(graph.collectionPages("missing").empty());
}

TEST_CASE("SiteGraph term entries match taxonomyEntries") {
  SiteConfig site;
  Collection posts;
  posts.name = "posts";
  site.collections.push_back(posts);
  Collection notes;
  notes.name = "notes";
  site.collections.push_back(notes);
  site.pages.push_back(makeEntry("blog/cpp.html", "B", "posts", "2024-01-01", "cpp"));
  site.pages.push_back(makeEntry("blog/rust.html", "A", "posts", "2025-01-01", "rust"));
  site.pages.push_back(makeEntry("notes/cpp.html", "C", "notes", "2025-06-01", "cpp"));
  TaxonomyConfig tags;
  tags.name = "tags";
  tags.collections = {"posts", "notes"};
  site.taxonomies.push_back(tags);

  const SiteGraph graph{site};

  REQUIRE(graph.taxonomy("tags") != nullptr);
  CHECK(graph.taxonomyForCollection("posts") != nullptr);
  CHECK(graph.taxonomyForCollection("notes") != nullptr);
  CHECK(graph.taxonomyForCollection("missing") == nullptr);

  const std::vector<const Page *> &entries = graph.termEntries("tags", "cpp");
  REQUIRE(entries.size() == 2);
  // Multiple collections sort newest first.
  CHECK(entries[0]->path == "notes/cpp.html");
  CHECK(entries[1]->path == "blog/cpp.html");

  CHECK(graph.termEntries("tags", "missing").empty());
  CHECK(graph.termEntries("missing", "cpp").empty());
}

TEST_CASE("SiteGraph exposes pages by kind and counts") {
  SiteConfig site;
  site.pages.push_back(makePage("index.html"));
  site.pages.push_back(makeEntry("blog/one.html", "One", "posts", "2024-01-01"));
  Page term = makePage("tags/cpp.html", "cpp");
  term.kind = PageKind::TaxonomyTerm;
  site.pages.push_back(term);
  Page pagination = makePage("blog/page/2.html", "Page 2");
  pagination.kind = PageKind::Pagination;
  site.pages.push_back(pagination);

  const SiteGraph graph{site};

  CHECK(graph.count(PageKind::Standalone) == 1);
  CHECK(graph.count(PageKind::CollectionEntry) == 1);
  CHECK(graph.count(PageKind::TaxonomyTerm) == 1);
  CHECK(graph.count(PageKind::Pagination) == 1);
  REQUIRE(graph.pagesByKind(PageKind::Standalone).size() == 1);
  CHECK(graph.pagesByKind(PageKind::Standalone)[0]->path == "index.html");
  REQUIRE(graph.pagesByKind(PageKind::CollectionEntry).size() == 1);
  CHECK(graph.pagesByKind(PageKind::CollectionEntry)[0]->path ==
        "blog/one.html");
}

TEST_CASE("SiteGraph selects and orders feed entries") {
  SiteConfig site;
  site.feed = FeedConfig{};
  site.feed->collections = {"posts"};
  site.pages.push_back(makePage("index.html"));
  site.pages.push_back(makeEntry("blog/old.html", "Old", "posts", "2024-01-01"));
  site.pages.push_back(makeEntry("blog/new.html", "New", "posts", "2025-01-01"));
  site.pages.push_back(makeEntry("notes/nope.html", "Nope", "notes", "2026-01-01"));

  const SiteGraph graph{site};

  REQUIRE(graph.feedEntries().size() == 2);
  CHECK(graph.feedEntries()[0]->path == "blog/new.html");
  CHECK(graph.feedEntries()[1]->path == "blog/old.html");

  site.feed->limit = 1;
  const SiteGraph limited{site};
  REQUIRE(limited.feedEntries().size() == 1);
  CHECK(limited.feedEntries()[0]->path == "blog/new.html");

  site.feed.reset();
  CHECK(SiteGraph{site}.feedEntries().empty());
}

TEST_CASE("SiteGraph orders sitemap pages by raw path") {
  SiteConfig site;
  site.sitemap = SitemapConfig{};
  site.pages.push_back(makePage("b.html"));
  site.pages.push_back(makePage("a.html"));
  site.pages.push_back(makePage("blog/c.html"));
  site.pages.push_back(makePage("a.html"));

  const SiteGraph graph{site};

  REQUIRE(graph.sitemapPages().size() == 3);
  CHECK(graph.sitemapPages()[0]->path == "a.html");
  CHECK(graph.sitemapPages()[1]->path == "b.html");
  CHECK(graph.sitemapPages()[2]->path == "blog/c.html");

  site.sitemap.reset();
  CHECK(SiteGraph{site}.sitemapPages().empty());
}

TEST_CASE("SiteGraph caches post navigation and related pages") {
  SiteConfig site;
  Collection posts;
  posts.name = "posts";
  posts.sort = CollectionSort::DateDesc;
  posts.related = 2;
  site.collections.push_back(posts);

  Page old = makeEntry("blog/old.html", "Old", "posts", "2024-01-01", "cpp");
  Page mid = makeEntry("blog/mid.html", "Mid", "posts", "2024-06-01", "cpp");
  mid.tags.push_back(Tag{"web", "web"});
  Page recent = makeEntry("blog/new.html", "New", "posts", "2025-01-01", "web");
  site.pages = {old, mid, recent};

  const SiteGraph graph{site};
  const Page &oldPage = site.pages[0];
  const Page &midPage = site.pages[1];
  const Page &recentPage = site.pages[2];

  CHECK(graph.navigation(recentPage).previous == nullptr);
  CHECK(graph.navigation(recentPage).next == &midPage);
  CHECK(graph.navigation(midPage).previous == &recentPage);
  CHECK(graph.navigation(midPage).next == &oldPage);
  CHECK(graph.navigation(oldPage).previous == &midPage);
  CHECK(graph.navigation(oldPage).next == nullptr);
  CHECK(graph.navigation(makePage("index.html")).previous == nullptr);

  const std::vector<RelatedPage> &related = graph.related(midPage);
  REQUIRE(related.size() == 2);
  CHECK(related[0].page == &recentPage);
  CHECK(related[0].sharedTagCount == 1);
  CHECK(related[1].page == &oldPage);
  CHECK(related[1].sharedTagCount == 1);
  CHECK(graph.related(makePage("index.html")).empty());
}

TEST_CASE("SiteGraph resolves taxonomy term paths") {
  SiteConfig site;
  Collection posts;
  posts.name = "posts";
  site.collections.push_back(posts);
  site.pages.push_back(
      makeEntry("blog/one.html", "One", "posts", "2024-01-01", "cpp"));

  TaxonomyConfig tags;
  tags.name = "tags";
  tags.collections = {"posts"};
  tags.permalink = "tags/{term}.html";
  site.taxonomies.push_back(tags);

  const SiteGraph graph{site};

  CHECK(graph.termPath("tags", "cpp") == "tags/cpp.html");
  CHECK(graph.termPath("tags", "missing").empty());
  CHECK(graph.termPath("missing", "cpp").empty());
  CHECK(relativeUrl("blog/one.html", graph.termPath("tags", "cpp")) ==
        "../tags/cpp.html");
  CHECK(relativeUrl("index.html", graph.termPath("tags", "cpp")) ==
        "tags/cpp.html");
  CHECK(graph.taxonomyForCollection("other") == nullptr);
}

TEST_CASE("SiteGraph collects referenced prose") {
  SiteConfig site;

  Page page = makePage("index.html");
  Element element;
  element.snippet = "card";
  element.from = "intro.md";
  Element nested;
  nested.snippet = "note";
  nested.from = "nested.md";
  element.slots["body"].push_back(nested);
  page.elements.push_back(element);
  site.pages.push_back(page);

  Element shared;
  shared.snippet = "footer";
  shared.from = "footer.md";
  site.slots["siteFooter"].push_back(shared);

  Collection collection;
  collection.name = "posts";
  CollectionEntry entry;
  entry.slug = "hello";
  entry.from = "post.md";
  Element entryElement;
  entryElement.snippet = "note";
  entryElement.from = "entry.md";
  entry.elements.push_back(entryElement);
  collection.entries.push_back(entry);
  site.collections.push_back(collection);

  const SiteGraph graph{site};

  const std::set<std::string> &prose = graph.referencedProse();
  CHECK(prose.contains("intro.md"));
  CHECK(prose.contains("nested.md"));
  CHECK(prose.contains("footer.md"));
  CHECK(prose.contains("post.md"));
  CHECK(prose.contains("entry.md"));
  CHECK_FALSE(prose.contains("orphan.md"));

  const PageInputs &pageInputs = graph.inputs(site.pages[0]);
  CHECK(pageInputs.snippets ==
        std::vector<std::string>{"card", "note", "page"});
  CHECK(pageInputs.prose ==
        std::vector<std::string>{"intro.md", "nested.md"});

  const PageInputs &sharedInputs = graph.sharedInputs();
  CHECK(sharedInputs.snippets == std::vector<std::string>{"footer"});
  CHECK(sharedInputs.prose == std::vector<std::string>{"footer.md"});
  CHECK(graph.inputs(makePage("missing.html")).snippets.empty());
}
