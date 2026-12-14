// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "config/content.hpp"
#include "config/graph.hpp"
#include "config/site.hpp"
#include <array>
#include <doctest/doctest.h>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace s3g;

namespace {

CollectionEntry makeEntry(std::string slug, std::string date,
                          bool draft = false) {
  CollectionEntry entry;
  entry.slug = std::move(slug);
  entry.title = "Title " + entry.slug;
  entry.date = std::move(date);
  entry.description = "Description";
  entry.from = "body.md";
  entry.draft = draft;
  return entry;
}

Collection makeCollection() {
  Collection collection;
  collection.name = "posts";
  collection.bodySnippet = "proseContent";
  collection.permalink = "blog/{slug}.html";
  return collection;
}

Page makeEntryPage(std::string slug, std::string path, std::string date,
                   std::string title) {
  Page page;
  page.path = std::move(path);
  page.kind = PageKind::CollectionEntry;
  page.collection = "posts";
  page.slug = std::move(slug);
  page.title = std::move(title);
  page.date = std::move(date);
  page.description = "Description";
  return page;
}

std::string dateFormatError(std::string_view format) {
  const std::expected<void, BuildError> result = validateDateFormat(format);
  return result ? std::string{} : result.error().message;
}

std::string permalinkError(std::string_view pattern,
                           const Collection &collection,
                           const CollectionEntry &entry) {
  const std::expected<std::string, BuildError> result =
      expandPermalink(pattern, collection, entry);
  return result ? std::string{} : result.error().message;
}

} // namespace

TEST_CASE("parseIsoDate accepts real calendar dates") {
  CHECK(parseIsoDate("2026-11-01").has_value());
  CHECK(parseIsoDate("2024-02-29").has_value());
  CHECK(isValidIsoDate("2000-02-29"));

  const std::optional<IsoDate> date = parseIsoDate("2026-11-01");
  REQUIRE(date.has_value());
  CHECK(date->year == 2026);
  CHECK(date->month == 11);
  CHECK(date->day == 1);
}

TEST_CASE("parseIsoDate rejects malformed and impossible dates") {
  CHECK_FALSE(parseIsoDate(""));
  CHECK_FALSE(parseIsoDate("2026-1-01"));
  CHECK_FALSE(parseIsoDate("2026/01/01"));
  CHECK_FALSE(parseIsoDate("2026-01-01x"));
  CHECK_FALSE(parseIsoDate("2026-13-01"));
  CHECK_FALSE(parseIsoDate("2026-00-01"));
  CHECK_FALSE(parseIsoDate("2026-04-31"));
  CHECK_FALSE(parseIsoDate("2023-02-29"));
  CHECK_FALSE(parseIsoDate("2027-02-29"));
}

TEST_CASE("validateDateFormat accepts every supported token") {
  CHECK(validateDateFormat("{year}-{month}-{day}").has_value());
  CHECK(validateDateFormat("{monthName} {monthShort}").has_value());
  CHECK(validateDateFormat("{weekdayName}, {weekdayShort}").has_value());
  CHECK(validateDateFormat("Posted on {day} {monthName} {year}.").has_value());
  CHECK(validateDateFormat("").has_value());
}

TEST_CASE("validateDateFormat rejects invalid token shapes") {
  CHECK_FALSE(validateDateFormat("{foo}").has_value());
  CHECK_FALSE(validateDateFormat("{}").has_value());
  CHECK_FALSE(validateDateFormat("{year{month}}").has_value());
  CHECK_FALSE(validateDateFormat("{year").has_value());
  CHECK_FALSE(validateDateFormat("year}").has_value());
}

TEST_CASE("validateDateFormat reports structural token errors") {
  CHECK(dateFormatError("{year") == "dateFormat: unclosed '{'");
  CHECK(dateFormatError("year}") == "dateFormat: unexpected '}'");
  CHECK(dateFormatError("{}") == "dateFormat: empty token '{}'");
  CHECK(dateFormatError("{year{month}}") ==
        "dateFormat: nested '{' in token '{year{month}'");
  CHECK(dateFormatError("{foo}") == "dateFormat: unknown token '{foo}'");
}

TEST_CASE("formatDate expands every token") {
  const std::string format = "{year}|{month}|{day}|{monthName}|{monthShort}|"
                             "{weekdayName}|{weekdayShort}";
  CHECK(formatDate("2026-11-01", format) ==
        "2026|11|01|November|Nov|Sunday|Sun");
  CHECK(formatDate("2024-02-29", "{weekdayName} {day} {monthName} {year}") ==
        "Thursday 29 February 2024");
}

TEST_CASE("formatDate keeps literal text and ignores empty or invalid dates") {
  CHECK(formatDate("2026-11-01", "Posted on {day}.") == "Posted on 01.");
  CHECK(formatDate("", "{year}").empty());
  CHECK(formatDate("not-a-date", "{year}").empty());
  CHECK(formatDate("2026-11-01", "") == "");
}

TEST_CASE("slugifyTag normalizes display forms") {
  CHECK(slugifyTag("  Static Sites  ") == "static-sites");
  CHECK(slugifyTag("C++") == "c");
  CHECK(slugifyTag("a__b") == "a-b");
  CHECK(slugifyTag("a - - b") == "a-b");
  CHECK(slugifyTag("Hello, World!") == "hello-world");
  CHECK(slugifyTag("a.b") == "ab");
  CHECK(slugifyTag("---") == "");
  CHECK(slugifyTag("!!!") == "");
  CHECK(slugifyTag("Ünïcode") == "ncode");
}

TEST_CASE("normalizeTags trims, deduplicates and rejects empty slugs") {
  const std::expected<std::vector<Tag>, BuildError> tags =
      normalizeTags({" Static Sites ", "static sites", "C++", "meta_meta"});
  REQUIRE(tags.has_value());
  REQUIRE(tags->size() == 3);
  CHECK(tags->at(0).name == "Static Sites");
  CHECK(tags->at(0).slug == "static-sites");
  CHECK(tags->at(1).name == "C++");
  CHECK(tags->at(1).slug == "c");
  CHECK(tags->at(2).name == "meta_meta");
  CHECK(tags->at(2).slug == "meta-meta");

  CHECK_FALSE(normalizeTags({"!!!"}).has_value());
}

TEST_CASE("expandPermalink substitutes every placeholder") {
  Collection collection = makeCollection();
  CollectionEntry entry = makeEntry("hello-world", "2026-11-01");

  const std::expected<std::string, BuildError> path = expandPermalink(
      "blog/{year}/{month}/{day}/{collection}/{slug}.html", collection, entry);
  REQUIRE(path.has_value());
  CHECK(*path == "blog/2026/11/01/posts/hello-world.html");
}

TEST_CASE("expandPermalink rejects invalid patterns") {
  Collection collection = makeCollection();
  CollectionEntry entry = makeEntry("hello", "2026-11-01");

  CHECK_FALSE(expandPermalink("blog/{collection}.html", collection, entry));
  CHECK_FALSE(expandPermalink("blog/{slug}.txt", collection, entry));
  CHECK_FALSE(expandPermalink("../{slug}.html", collection, entry));
  CHECK_FALSE(expandPermalink("blog/{unknown}/{slug}.html", collection,
                              entry));
  CHECK_FALSE(expandPermalink("blog/{slug.html", collection, entry));

  CollectionEntry badDate = makeEntry("hello", "2026-13-01");
  CHECK_FALSE(expandPermalink("blog/{slug}.html", collection, badDate));
}

TEST_CASE("expandPermalink reports structural token errors") {
  Collection collection = makeCollection();
  CollectionEntry entry = makeEntry("hello", "2026-11-01");

  CHECK(permalinkError("blog/{slug}{.html", collection, entry) ==
        "permalink: unclosed '{'");
  CHECK(permalinkError("blog/{slug}}.html", collection, entry) ==
        "permalink: unexpected '}'");
  CHECK(permalinkError("blog/{slug}/{}.html", collection, entry) ==
        "permalink: invalid token '{}'");
  CHECK(permalinkError("blog/{slug}/{x{y}.html", collection, entry) ==
        "permalink: invalid token '{x{y}'");
  CHECK(permalinkError("blog/{unknown}/{slug}.html", collection, entry) ==
        "permalink: unknown token '{unknown}'");
}

TEST_CASE("relativeUrl resolves against the linking page") {
  CHECK(relativeUrl("index.html", "blog/x.html") == "blog/x.html");
  CHECK(relativeUrl("blog/index.html", "blog/x.html") == "x.html");
  CHECK(relativeUrl("blog/x.html", "about.html") == "../about.html");
  CHECK(relativeUrl("blog/x.html", "blog/y.html") == "y.html");
  CHECK(relativeUrl("a/b/c.html", "a/d.html") == "../d.html");
}

TEST_CASE("relativeUrl percent-encodes path segments") {
  CHECK(relativeUrl("index.html", "a b.html") == "a%20b.html");
  CHECK(relativeUrl("index.html", "sub/ü.html") == "sub/%C3%BC.html");
  CHECK(relativeUrl("blog/x.html", "blog/café.html") == "caf%C3%A9.html");
}

TEST_CASE("absoluteUrl normalizes the site base") {
  CHECK(absoluteUrl("", "index.html").empty());
  CHECK(absoluteUrl("https://example.com/", "blog/x.html") ==
        "https://example.com/blog/x.html");
  CHECK(absoluteUrl("https://example.com///", "index.html") ==
        "https://example.com/index.html");
  CHECK(absoluteUrl("https://example.com/base", "a b.html") ==
        "https://example.com/base/a%20b.html");
  CHECK(normalizeSiteUrl("https://example.com/") == "https://example.com");
}

TEST_CASE("decodeUrlPath reverses percent encoding") {
  CHECK(decodeUrlPath("a%20b.html").value() == "a b.html");
  CHECK(decodeUrlPath("sub/%C3%BC.html").value() == "sub/ü.html");
  CHECK(decodeUrlPath("plain.html").value() == "plain.html");
  CHECK_FALSE(decodeUrlPath("%ZZ.html").has_value());
  CHECK_FALSE(decodeUrlPath("%2.html").has_value());
}

TEST_CASE("expandCollections lowers entries into pages") {
  SiteConfig site;
  site.author = "Site Author";

  Collection collection = makeCollection();
  collection.layout = "page";
  collection.entries.push_back(makeEntry("hello", "2026-11-01"));
  site.collections.push_back(collection);

  REQUIRE(expandCollections(site, false).has_value());
  REQUIRE(site.pages.size() == 1);

  const Page &page = site.pages[0];
  CHECK(page.path == "blog/hello.html");
  CHECK(page.kind == PageKind::CollectionEntry);
  CHECK(page.title == "Title hello");
  CHECK(page.date == "2026-11-01");
  CHECK(page.description == "Description");
  CHECK(page.summary == "Description");
  CHECK(page.author == "Site Author");
  CHECK(page.layout == "page");
  CHECK(page.collection == "posts");
  CHECK(page.slug == "hello");
  REQUIRE(page.elements.size() == 1);
  CHECK(page.elements[0].snippet == "proseContent");
  REQUIRE(page.elements[0].from.has_value());
  CHECK(*page.elements[0].from == "body.md");
}

TEST_CASE("expandCollections honors summary, author and layout overrides") {
  SiteConfig site;
  site.author = "Site Author";

  Collection collection = makeCollection();
  collection.layout = "page";
  CollectionEntry entry = makeEntry("hello", "2026-11-01");
  entry.summary = "A short summary";
  entry.author = "Entry Author";
  entry.layout = "post";
  collection.entries.push_back(entry);
  site.collections.push_back(collection);

  REQUIRE(expandCollections(site, false).has_value());
  REQUIRE(site.pages.size() == 1);
  CHECK(site.pages[0].summary == "A short summary");
  CHECK(site.pages[0].author == "Entry Author");
  CHECK(site.pages[0].layout == "post");
}

TEST_CASE("expandCollections normalizes and deduplicates tags") {
  SiteConfig site;
  Collection collection = makeCollection();
  CollectionEntry entry = makeEntry("hello", "2026-11-01");
  entry.tags = {" Static Sites ", "static sites", "C++"};
  collection.entries.push_back(entry);
  site.collections.push_back(collection);

  REQUIRE(expandCollections(site, false).has_value());
  REQUIRE(site.pages.size() == 1);
  REQUIRE(site.pages[0].tags.size() == 2);
  CHECK(site.pages[0].tags[0].name == "Static Sites");
  CHECK(site.pages[0].tags[0].slug == "static-sites");
  CHECK(site.pages[0].tags[1].slug == "c");
}

TEST_CASE("expandCollections keeps extra scalar values") {
  SiteConfig site;
  Collection collection = makeCollection();
  CollectionEntry entry = makeEntry("hello", "2026-11-01");
  entry.values["byline"] = "Alice";
  collection.entries.push_back(entry);
  site.collections.push_back(collection);

  REQUIRE(expandCollections(site, false).has_value());
  REQUIRE(site.pages.size() == 1);
  CHECK(site.pages[0].values.at("byline") == "Alice");
}

TEST_CASE("expandCollections filters drafts unless requested") {
  SiteConfig site;
  Collection collection = makeCollection();
  collection.entries.push_back(makeEntry("published", "2026-11-01"));
  collection.entries.push_back(makeEntry("secret", "2026-11-02", true));
  site.collections.push_back(collection);

  REQUIRE(expandCollections(site, false).has_value());
  REQUIRE(site.pages.size() == 1);
  CHECK(site.pages[0].slug == "published");

  SiteConfig withDrafts;
  withDrafts.collections.push_back(collection);
  REQUIRE(expandCollections(withDrafts, true).has_value());
  REQUIRE(withDrafts.pages.size() == 2);
  CHECK(withDrafts.pages[0].slug == "published");
  CHECK(withDrafts.pages[1].slug == "secret");
  CHECK(withDrafts.pages[1].draft);
}

TEST_CASE("expandCollections accepts an explicit entry path") {
  SiteConfig site;
  Collection collection = makeCollection();
  CollectionEntry entry = makeEntry("hello", "2026-11-01");
  entry.path = "custom/hello.html";
  collection.entries.push_back(entry);
  site.collections.push_back(collection);

  REQUIRE(expandCollections(site, false).has_value());
  REQUIRE(site.pages.size() == 1);
  CHECK(site.pages[0].path == "custom/hello.html");
}

TEST_CASE("expandCollections uses entry elements instead of from") {
  SiteConfig site;
  Collection collection = makeCollection();
  CollectionEntry entry = makeEntry("hello", "2026-11-01");
  entry.from.reset();
  Element element;
  element.snippet = "card";
  element.values["name"] = "Hello";
  entry.elements.push_back(element);
  collection.entries.push_back(entry);
  site.collections.push_back(collection);

  REQUIRE(expandCollections(site, false).has_value());
  REQUIRE(site.pages.size() == 1);
  REQUIRE(site.pages[0].elements.size() == 1);
  CHECK(site.pages[0].elements[0].snippet == "card");
  CHECK_FALSE(site.pages[0].elements[0].from.has_value());
}

TEST_CASE("expandCollections rejects invalid entry shapes") {
  SiteConfig site;
  Collection collection = makeCollection();

  CollectionEntry both = makeEntry("both", "2026-11-01");
  Element element;
  element.snippet = "card";
  both.elements.push_back(element);
  collection.entries.push_back(both);
  site.collections.push_back(collection);

  CHECK_FALSE(expandCollections(site, false).has_value());
}

TEST_CASE("expandCollections requires from or elements") {
  SiteConfig site;
  Collection collection = makeCollection();
  CollectionEntry neither = makeEntry("neither", "2026-11-01");
  neither.from.reset();
  collection.entries.push_back(neither);
  site.collections.push_back(collection);

  CHECK_FALSE(expandCollections(site, false).has_value());
}

TEST_CASE("expandCollections rejects invalid dates and empty descriptions") {
  {
    SiteConfig site;
    Collection collection = makeCollection();
    collection.entries.push_back(makeEntry("bad", "2026-13-01"));
    site.collections.push_back(collection);
    const std::expected<void, BuildError> result = expandCollections(site, false);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().formatted().find("invalid date") != std::string::npos);
  }
  {
    SiteConfig site;
    Collection collection = makeCollection();
    CollectionEntry entry = makeEntry("empty", "2026-11-01");
    entry.description.clear();
    collection.entries.push_back(entry);
    site.collections.push_back(collection);
    const std::expected<void, BuildError> result = expandCollections(site, false);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().formatted().find("description") != std::string::npos);
  }
}

TEST_CASE("expandCollections rejects duplicate slugs and output paths") {
  {
    SiteConfig site;
    Collection collection = makeCollection();
    collection.entries.push_back(makeEntry("same", "2026-11-01"));
    collection.entries.push_back(makeEntry("same", "2026-11-02"));
    site.collections.push_back(collection);
    CHECK_FALSE(expandCollections(site, false).has_value());
  }
  {
    SiteConfig site;
    Collection collection = makeCollection();
    collection.entries.push_back(makeEntry("first", "2026-11-01"));
    CollectionEntry second = makeEntry("second", "2026-11-02");
    second.path = "blog/first.html";
    collection.entries.push_back(second);
    site.collections.push_back(collection);
    CHECK_FALSE(expandCollections(site, false).has_value());
  }
}

TEST_CASE("expandCollections rejects reserved and duplicate collection names") {
  {
    SiteConfig site;
    Collection collection = makeCollection();
    collection.name = "tags";
    collection.entries.push_back(makeEntry("hello", "2026-11-01"));
    site.collections.push_back(collection);
    CHECK_FALSE(expandCollections(site, false).has_value());
  }
  {
    SiteConfig site;
    Collection first = makeCollection();
    first.entries.push_back(makeEntry("one", "2026-11-01"));
    Collection second = makeCollection();
    second.entries.push_back(makeEntry("two", "2026-11-02"));
    site.collections.push_back(first);
    site.collections.push_back(second);
    CHECK_FALSE(expandCollections(site, false).has_value());
  }
}

TEST_CASE("expandCollections rejects invalid tags and permalinks") {
  {
    SiteConfig site;
    Collection collection = makeCollection();
    CollectionEntry entry = makeEntry("hello", "2026-11-01");
    entry.tags = {"!!!"};
    collection.entries.push_back(entry);
    site.collections.push_back(collection);
    CHECK_FALSE(expandCollections(site, false).has_value());
  }
  {
    SiteConfig site;
    Collection collection = makeCollection();
    collection.permalink = "blog/{collection}.html";
    collection.entries.push_back(makeEntry("hello", "2026-11-01"));
    site.collections.push_back(collection);
    CHECK_FALSE(expandCollections(site, false).has_value());
  }
}

TEST_CASE("sortedCollectionPages follows each sort order") {
  SiteConfig site;
  site.pages.push_back(
      makeEntryPage("b", "blog/b.html", "2026-01-02", "Beta"));
  site.pages.push_back(
      makeEntryPage("c", "blog/c.html", "2026-01-01", "Alpha"));
  site.pages.push_back(
      makeEntryPage("a", "blog/a.html", "2026-01-02", "Gamma"));

  Collection collection;
  collection.name = "posts";

  collection.sort = CollectionSort::Config;
  std::vector<const Page *> pages =
      sortedCollectionPages(site, collection);
  REQUIRE(pages.size() == 3);
  CHECK(pages[0]->slug == "b");
  CHECK(pages[1]->slug == "c");
  CHECK(pages[2]->slug == "a");

  collection.sort = CollectionSort::DateDesc;
  pages = sortedCollectionPages(site, collection);
  CHECK(pages[0]->slug == "a");
  CHECK(pages[1]->slug == "b");
  CHECK(pages[2]->slug == "c");

  collection.sort = CollectionSort::DateAsc;
  pages = sortedCollectionPages(site, collection);
  CHECK(pages[0]->slug == "c");
  CHECK(pages[1]->slug == "a");
  CHECK(pages[2]->slug == "b");

  collection.sort = CollectionSort::Title;
  pages = sortedCollectionPages(site, collection);
  CHECK(pages[0]->slug == "c");
  CHECK(pages[1]->slug == "b");
  CHECK(pages[2]->slug == "a");
}

TEST_CASE("sortedCollectionPages ignores other collections and page kinds") {
  SiteConfig site;
  site.pages.push_back(makeEntryPage("a", "blog/a.html", "2026-01-01", "A"));

  Page other = makeEntryPage("b", "other/b.html", "2026-01-02", "B");
  other.collection = "other";
  site.pages.push_back(other);

  Page standalone;
  standalone.path = "index.html";
  standalone.title = "Home";
  site.pages.push_back(standalone);

  Collection collection;
  collection.name = "posts";
  const std::vector<const Page *> pages =
      sortedCollectionPages(site, collection);
  REQUIRE(pages.size() == 1);
  CHECK(pages[0]->slug == "a");
}

namespace {

TaxonomyConfig makeTaxonomy() {
  TaxonomyConfig taxonomy;
  taxonomy.name = "tags";
  taxonomy.collections = {"posts"};
  taxonomy.permalink = "tags/{term}.html";
  taxonomy.layout = "tag";
  taxonomy.title = "Posts tagged {term}";
  taxonomy.description = "All posts tagged {term}.";
  return taxonomy;
}

PaginationConfig makePagination() {
  PaginationConfig pagination;
  pagination.pageSize = 2;
  pagination.firstPath = "blog/index.html";
  pagination.permalink = "blog/page/{page}.html";
  pagination.layout = "list";
  pagination.title = "Posts - page {page} of {totalPages}";
  pagination.description = "Page {page} of all posts.";
  return pagination;
}

void addTaggedEntry(Collection &collection, std::string slug, std::string date,
                    std::vector<std::string> tags, bool draft = false) {
  CollectionEntry entry = makeEntry(slug, date, draft);
  entry.tags = std::move(tags);
  collection.entries.push_back(std::move(entry));
}

} // namespace

TEST_CASE("expandTaxonomies derives terms from published entries") {
  SiteConfig site;
  Collection collection = makeCollection();
  addTaggedEntry(collection, "one", "2026-11-01", {"Static Sites", "C++"});
  addTaggedEntry(collection, "two", "2026-11-02", {"Static Sites", "Secret"},
                 true);
  addTaggedEntry(collection, "three", "2026-11-03", {"static sites", "Meta"});
  site.collections.push_back(collection);
  site.taxonomies.push_back(makeTaxonomy());

  REQUIRE(expandCollections(site, false).has_value());
  REQUIRE(expandTaxonomies(site).has_value());

  REQUIRE(site.pages.size() == 5);
  const Page &firstTerm = site.pages[2];
  CHECK(firstTerm.path == "tags/c.html");
  CHECK(firstTerm.kind == PageKind::TaxonomyTerm);
  CHECK(firstTerm.term == "C++");
  CHECK(firstTerm.termSlug == "c");
  CHECK(firstTerm.title == "Posts tagged C++");
  CHECK(firstTerm.description == "All posts tagged C++.");

  const Page &staticSites = site.pages[4];
  CHECK(staticSites.path == "tags/static-sites.html");
  CHECK(staticSites.term == "Static Sites");
  CHECK(staticSites.termSlug == "static-sites");
  CHECK(staticSites.taxonomy == "tags");
  CHECK(staticSites.layout == "tag");
  CHECK(staticSites.summary == staticSites.description);
  CHECK(staticSites.date.empty());
  CHECK(staticSites.tags.empty());

  for (const Page &page : site.pages) {
    CHECK(page.termSlug != "secret");
  }
}

TEST_CASE("expandTaxonomies emits config order then term slug order") {
  SiteConfig site;
  Collection collection = makeCollection();
  addTaggedEntry(collection, "one", "2026-11-01", {"Zeta", "Alpha"});
  site.collections.push_back(collection);

  TaxonomyConfig first = makeTaxonomy();
  first.name = "tags";
  first.permalink = "tags/{term}.html";
  TaxonomyConfig second = makeTaxonomy();
  second.name = "topics";
  second.permalink = "topics/{term}.html";
  site.taxonomies.push_back(first);
  site.taxonomies.push_back(second);

  REQUIRE(expandCollections(site, false).has_value());
  REQUIRE(expandTaxonomies(site).has_value());
  REQUIRE(site.pages.size() == 5);
  CHECK(site.pages[1].path == "tags/alpha.html");
  CHECK(site.pages[2].path == "tags/zeta.html");
  CHECK(site.pages[3].path == "topics/alpha.html");
  CHECK(site.pages[4].path == "topics/zeta.html");
}

TEST_CASE("expandTaxonomies merges multiple collections deterministically") {
  SiteConfig site;
  Collection posts = makeCollection();
  addTaggedEntry(posts, "post", "2026-11-02", {"Shared"});
  Collection notes = makeCollection();
  notes.name = "notes";
  notes.permalink = "notes/{slug}.html";
  addTaggedEntry(notes, "note", "2026-11-03", {"shared"});
  site.collections.push_back(posts);
  site.collections.push_back(notes);

  TaxonomyConfig taxonomy = makeTaxonomy();
  taxonomy.collections = {"posts", "notes"};
  site.taxonomies.push_back(taxonomy);

  REQUIRE(expandCollections(site, false).has_value());
  REQUIRE(expandTaxonomies(site).has_value());
  REQUIRE(site.pages.size() == 3);
  CHECK(site.pages[2].path == "tags/shared.html");
  CHECK(site.pages[2].term == "Shared");

  const SiteGraph graph{site};
  const std::vector<const Page *> entries =
      graph.termEntries(taxonomy.name, "shared");
  REQUIRE(entries.size() == 2);
  // Date descending outranks collection name when collections are merged.
  CHECK(entries[0]->slug == "note");
  CHECK(entries[1]->slug == "post");
}

TEST_CASE("expandTaxonomies rejects invalid taxonomy configuration") {
  {
    SiteConfig site;
    Collection collection = makeCollection();
    addTaggedEntry(collection, "one", "2026-11-01", {"Tag"});
    site.collections.push_back(collection);
    TaxonomyConfig taxonomy = makeTaxonomy();
    taxonomy.collections = {"missing"};
    site.taxonomies.push_back(taxonomy);
    REQUIRE(expandCollections(site, false).has_value());
    const std::expected<void, BuildError> result = expandTaxonomies(site);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().formatted().find("unknown collection") !=
          std::string::npos);
  }
  {
    SiteConfig site;
    Collection collection = makeCollection();
    addTaggedEntry(collection, "one", "2026-11-01", {"Tag"});
    site.collections.push_back(collection);
    TaxonomyConfig taxonomy = makeTaxonomy();
    taxonomy.permalink = "tags/index.html";
    site.taxonomies.push_back(taxonomy);
    REQUIRE(expandCollections(site, false).has_value());
    const std::expected<void, BuildError> result = expandTaxonomies(site);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().formatted().find("{term}") != std::string::npos);
  }
  {
    SiteConfig site;
    Collection collection = makeCollection();
    addTaggedEntry(collection, "one", "2026-11-01", {"Tag"});
    site.collections.push_back(collection);
    TaxonomyConfig taxonomy = makeTaxonomy();
    taxonomy.name = "posts";
    site.taxonomies.push_back(taxonomy);
    REQUIRE(expandCollections(site, false).has_value());
    const std::expected<void, BuildError> result = expandTaxonomies(site);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().formatted().find("collides") != std::string::npos);
  }
  {
    SiteConfig site;
    Collection collection = makeCollection();
    addTaggedEntry(collection, "one", "2026-11-01", {"Tag"});
    site.collections.push_back(collection);
    TaxonomyConfig taxonomy = makeTaxonomy();
    taxonomy.name = "nav";
    site.taxonomies.push_back(taxonomy);
    REQUIRE(expandCollections(site, false).has_value());
    const std::expected<void, BuildError> result = expandTaxonomies(site);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().formatted().find("reserved") != std::string::npos);
  }
}

TEST_CASE("expandTaxonomies rejects term path collisions") {
  SiteConfig site;
  Collection collection = makeCollection();
  addTaggedEntry(collection, "one", "2026-11-01", {"Tag"});
  site.collections.push_back(collection);
  site.taxonomies.push_back(makeTaxonomy());

  Page manual;
  manual.path = "tags/tag.html";
  manual.title = "Manual";
  site.pages.push_back(manual);

  REQUIRE(expandCollections(site, false).has_value());
  const std::expected<void, BuildError> result = expandTaxonomies(site);
  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().formatted().find("duplicated") != std::string::npos);
}

TEST_CASE("expandTaxonomies leaves zero-term taxonomies empty") {
  SiteConfig site;
  Collection collection = makeCollection();
  addTaggedEntry(collection, "one", "2026-11-01", {});
  site.collections.push_back(collection);
  site.taxonomies.push_back(makeTaxonomy());

  REQUIRE(expandCollections(site, false).has_value());
  REQUIRE(expandTaxonomies(site).has_value());
  CHECK(site.pages.size() == 1);
}

TEST_CASE("expandPagination emits stable page slices") {
  SiteConfig site;
  Collection collection = makeCollection();
  collection.paginate = makePagination();
  const std::array<std::string, 4> slugs{"a", "b", "c", "d"};
  const std::array<std::string, 4> dates{"2026-11-01", "2026-11-02",
                                         "2026-11-03", "2026-11-04"};
  for (size_t index = 0; index < slugs.size(); ++index) {
    addTaggedEntry(collection, slugs[index], dates[index], {});
  }
  site.collections.push_back(collection);

  REQUIRE(expandCollections(site, false).has_value());
  REQUIRE(expandPagination(site).has_value());
  REQUIRE(site.pages.size() == 6);

  const Page &first = site.pages[4];
  CHECK(first.path == "blog/index.html");
  CHECK(first.kind == PageKind::Pagination);
  CHECK(first.title == "Posts - page 1 of 2");
  CHECK(first.description == "Page 1 of all posts.");
  CHECK(first.collection == "posts");
  CHECK(first.paginationCollection == "posts");
  CHECK(first.paginationFirstPath == "blog/index.html");
  CHECK(first.pageNumber == 1);
  CHECK(first.totalPages == 2);
  CHECK(first.date.empty());

  const Page &second = site.pages[5];
  CHECK(second.path == "blog/page/2.html");
  CHECK(second.title == "Posts - page 2 of 2");
  CHECK(second.pageNumber == 2);
}

TEST_CASE("expandPagination emits one page for an empty collection") {
  SiteConfig site;
  Collection collection = makeCollection();
  collection.paginate = makePagination();
  addTaggedEntry(collection, "secret", "2026-11-01", {}, true);
  site.collections.push_back(collection);

  REQUIRE(expandCollections(site, false).has_value());
  REQUIRE(expandPagination(site).has_value());
  REQUIRE(site.pages.size() == 1);
  CHECK(site.pages[0].path == "blog/index.html");
  CHECK(site.pages[0].pageNumber == 1);
  CHECK(site.pages[0].totalPages == 1);
}

TEST_CASE("expandPagination avoids an empty trailing page") {
  SiteConfig site;
  Collection collection = makeCollection();
  collection.paginate = makePagination();
  addTaggedEntry(collection, "a", "2026-11-01", {});
  addTaggedEntry(collection, "b", "2026-11-02", {});
  site.collections.push_back(collection);

  REQUIRE(expandCollections(site, false).has_value());
  REQUIRE(expandPagination(site).has_value());
  CHECK(site.pages.size() == 3);
  CHECK(site.pages[2].totalPages == 1);
}

TEST_CASE("expandPagination rejects collisions and invalid patterns") {
  {
    SiteConfig site;
    Collection collection = makeCollection();
    collection.paginate = makePagination();
    collection.paginate->firstPath = "index.html";
    addTaggedEntry(collection, "a", "2026-11-01", {});
    site.collections.push_back(collection);
    Page manual;
    manual.path = "index.html";
    manual.title = "Home";
    site.pages.push_back(manual);
    REQUIRE(expandCollections(site, false).has_value());
    const std::expected<void, BuildError> result = expandPagination(site);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().formatted().find("remove the page") !=
          std::string::npos);
    CHECK(result.error().formatted().find("paginate.firstPath") !=
          std::string::npos);
  }
  {
    SiteConfig site;
    Collection collection = makeCollection();
    collection.paginate = makePagination();
    collection.paginate->permalink = "blog/page.html";
    addTaggedEntry(collection, "a", "2026-11-01", {});
    site.collections.push_back(collection);
    REQUIRE(expandCollections(site, false).has_value());
    const std::expected<void, BuildError> result = expandPagination(site);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().formatted().find("{page}") != std::string::npos);
  }
  {
    SiteConfig site;
    Collection collection = makeCollection();
    collection.paginate = makePagination();
    collection.paginate->pageSize = 0;
    addTaggedEntry(collection, "a", "2026-11-01", {});
    site.collections.push_back(collection);
    REQUIRE(expandCollections(site, false).has_value());
    const std::expected<void, BuildError> result = expandPagination(site);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().formatted().find("pageSize") != std::string::npos);
  }
}

TEST_CASE("computePrevNext follows collection sort order") {
  SiteConfig site;
  Collection collection = makeCollection();
  collection.sort = CollectionSort::DateDesc;
  addTaggedEntry(collection, "one", "2026-11-01", {});
  addTaggedEntry(collection, "two", "2026-11-02", {});
  addTaggedEntry(collection, "three", "2026-11-03", {});
  site.collections.push_back(collection);
  REQUIRE(expandCollections(site, false).has_value());

  const SiteGraph graph{site};
  const PostNavigation newest = graph.navigation(site.pages[2]);
  CHECK(newest.previous == nullptr);
  REQUIRE(newest.next != nullptr);
  CHECK(newest.next->slug == "two");

  const PostNavigation middle = graph.navigation(site.pages[1]);
  REQUIRE(middle.previous != nullptr);
  REQUIRE(middle.next != nullptr);
  CHECK(middle.previous->slug == "three");
  CHECK(middle.next->slug == "one");

  const PostNavigation oldest = graph.navigation(site.pages[0]);
  REQUIRE(oldest.previous != nullptr);
  CHECK(oldest.previous->slug == "two");
  CHECK(oldest.next == nullptr);
}

TEST_CASE("computeRelated ranks shared tags then date and slug") {
  SiteConfig site;
  Collection collection = makeCollection();
  collection.related = 2;
  addTaggedEntry(collection, "target", "2026-11-04", {"alpha", "beta"});
  addTaggedEntry(collection, "two-shared", "2026-11-01", {"alpha", "beta"});
  addTaggedEntry(collection, "one-shared", "2026-11-03", {"alpha"});
  addTaggedEntry(collection, "zero", "2026-11-05", {"gamma"});
  addTaggedEntry(collection, "draft", "2026-11-06", {"alpha", "beta"}, true);
  site.collections.push_back(collection);
  REQUIRE(expandCollections(site, false).has_value());

  const SiteGraph graph{site};
  const std::vector<RelatedPage> related = graph.related(site.pages[0]);
  REQUIRE(related.size() == 2);
  CHECK(related[0].page->slug == "two-shared");
  CHECK(related[0].sharedTagCount == 2);
  CHECK(related[1].page->slug == "one-shared");
  CHECK(related[1].sharedTagCount == 1);

  collection.related = 0;
  site.collections[0].related = 0;
  const SiteGraph withoutRelated{site};
  CHECK(withoutRelated.related(site.pages[0]).empty());
}

TEST_CASE("computeRelated excludes other collections") {
  SiteConfig site;
  Collection posts = makeCollection();
  posts.related = 5;
  addTaggedEntry(posts, "post", "2026-11-01", {"shared"});
  Collection notes = makeCollection();
  notes.name = "notes";
  notes.permalink = "notes/{slug}.html";
  addTaggedEntry(notes, "note", "2026-11-02", {"shared"});
  site.collections.push_back(posts);
  site.collections.push_back(notes);
  REQUIRE(expandCollections(site, false).has_value());

  const SiteGraph graph{site};
  const std::vector<RelatedPage> related = graph.related(site.pages[0]);
  CHECK(related.empty());
}

TEST_CASE("taxonomy term paths resolve relative to pages") {
  SiteConfig site;
  Collection collection = makeCollection();
  addTaggedEntry(collection, "one", "2026-11-01", {"Static Sites"});
  site.collections.push_back(collection);
  site.taxonomies.push_back(makeTaxonomy());
  REQUIRE(expandCollections(site, false).has_value());

  const SiteGraph graph{site};
  const std::string_view path = graph.termPath("tags", "static-sites");
  CHECK(relativeUrl("blog/one.html", path) == "../tags/static-sites.html");
  CHECK(relativeUrl("index.html", path) == "tags/static-sites.html");
  CHECK(graph.taxonomyForCollection("other") == nullptr);

  site.taxonomies.clear();
  const SiteGraph withoutTaxonomy{site};
  CHECK(withoutTaxonomy.termPath("tags", "static-sites").empty());
}

TEST_CASE("taxonomy text and pagination text expand their tokens") {
  TaxonomyConfig taxonomy = makeTaxonomy();
  const Tag term{.name = "Static Sites", .slug = "static-sites"};
  CHECK(expandTaxonomyText("{term}|{termSlug}|{taxonomy}", taxonomy, term) ==
        "Static Sites|static-sites|tags");
  CHECK(expandPaginationText("{collection}|{page}|{totalPages}", "posts", 2,
                             3) == "posts|2|3");
  CHECK(expandPaginationPath(makePagination(), 1) == "blog/index.html");
  CHECK(expandPaginationPath(makePagination(), 2) == "blog/page/2.html");
}

TEST_CASE("isInternalLink distinguishes external targets") {
  CHECK_FALSE(isInternalLink(""));
  CHECK_FALSE(isInternalLink("#section"));
  CHECK_FALSE(isInternalLink("https://example.com/page.html"));
  CHECK_FALSE(isInternalLink("mailto:user@example.com"));
  CHECK_FALSE(isInternalLink("//cdn.example.com/file.css"));
  CHECK(isInternalLink("page.html"));
  CHECK(isInternalLink("/page.html"));
  CHECK(isInternalLink("../page.html"));
}
