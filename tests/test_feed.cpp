// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "output/feed.hpp"
#include "config/graph.hpp"
#include <doctest/doctest.h>
#include <expected>
#include <string>
#include <vector>

using namespace s3g;

namespace {

Page entry(std::string slug, std::string path, std::string title,
           std::string date, std::string summary) {
  Page page;
  page.kind = PageKind::CollectionEntry;
  page.collection = "posts";
  page.slug = std::move(slug);
  page.path = std::move(path);
  page.title = std::move(title);
  page.date = std::move(date);
  page.description = summary;
  page.summary = std::move(summary);
  return page;
}

SiteConfig feedSite() {
  SiteConfig site;
  site.title = "Blog";
  site.url = "https://example.com";
  site.author = "Jane Doe";
  site.description = "Notes.";
  site.feed = FeedConfig{};
  site.sitemap = SitemapConfig{};
  return site;
}

std::expected<std::string, BuildError> feedXml(const SiteConfig &site) {
  return generateAtomFeed(site, SiteGraph{site});
}

std::expected<std::string, BuildError> sitemapXml(const SiteConfig &site) {
  return generateSitemap(site, SiteGraph{site});
}

std::vector<std::string> webWarnings(const SiteConfig &site) {
  return validateWebOutputs(site, SiteGraph{site});
}

} // namespace

TEST_CASE("generateAtomFeed emits the golden Atom document") {
  SiteConfig site = feedSite();
  site.pages.push_back(entry("older", "blog/older.html", "Older",
                             "2026-11-01", "First post."));
  site.pages.push_back(entry("newer", "blog/newer.html", "Newer",
                             "2026-11-08", "Second post."));
  site.pages[0].tags = {Tag{"Zeta", "zeta"}, Tag{"Alpha", "alpha"}};

  const std::expected<std::string, BuildError> xml = feedXml(site);
  REQUIRE(xml.has_value());
  CHECK(*xml == R"(<?xml version="1.0" encoding="utf-8"?>
<feed xmlns="http://www.w3.org/2005/Atom">
  <id>https://example.com/feed.xml</id>
  <title>Blog</title>
  <subtitle>Notes.</subtitle>
  <updated>2026-11-08T00:00:00Z</updated>
  <author><name>Jane Doe</name></author>
  <link rel="self" href="https://example.com/feed.xml"/>
  <link rel="alternate" href="https://example.com/"/>
  <entry>
    <id>https://example.com/blog/newer.html</id>
    <title>Newer</title>
    <link rel="alternate" href="https://example.com/blog/newer.html"/>
    <published>2026-11-08T00:00:00Z</published>
    <updated>2026-11-08T00:00:00Z</updated>
    <summary type="text">Second post.</summary>
    <author><name>Jane Doe</name></author>
  </entry>
  <entry>
    <id>https://example.com/blog/older.html</id>
    <title>Older</title>
    <link rel="alternate" href="https://example.com/blog/older.html"/>
    <published>2026-11-01T00:00:00Z</published>
    <updated>2026-11-01T00:00:00Z</updated>
    <summary type="text">First post.</summary>
    <author><name>Jane Doe</name></author>
    <category term="alpha"/>
    <category term="zeta"/>
  </entry>
</feed>
)");
  CHECK(xml->ends_with('\n'));
}

TEST_CASE("generateAtomFeed applies limit after sorting") {
  SiteConfig site = feedSite();
  site.feed->limit = 1;
  site.pages.push_back(entry("older", "blog/older.html", "Older",
                             "2026-11-01", "First post."));
  site.pages.push_back(entry("newer", "blog/newer.html", "Newer",
                             "2026-11-08", "Second post."));

  const std::expected<std::string, BuildError> xml = feedXml(site);
  REQUIRE(xml.has_value());
  CHECK(xml->find("<updated>2026-11-08T00:00:00Z</updated>") !=
        std::string::npos);
  CHECK(xml->find("blog/newer.html") != std::string::npos);
  CHECK(xml->find("blog/older.html") == std::string::npos);
}

TEST_CASE("generateAtomFeed filters collections and excludes standalone pages") {
  SiteConfig site = feedSite();
  site.feed->collections = {"posts"};
  site.pages.push_back(entry("post", "blog/post.html", "Post", "2026-11-01",
                             "Post summary."));
  Page note;
  note.path = "notes/note.html";
  note.title = "Note";
  note.date = "2026-11-02";
  site.pages.push_back(note);

  const std::expected<std::string, BuildError> xml = feedXml(site);
  REQUIRE(xml.has_value());
  CHECK(xml->find("blog/post.html") != std::string::npos);
  CHECK(xml->find("notes/note.html") == std::string::npos);
}

TEST_CASE("generateAtomFeed escapes XML text and attributes") {
  SiteConfig site = feedSite();
  site.title = "Tom & Jerry";
  Page post = entry("post", "blog/post.html", "A < B & \"C\"", "2026-11-01",
                    "He said 'hi' & left.");
  post.tags = {Tag{"A&B", "a-b"}};
  site.pages.push_back(post);

  const std::expected<std::string, BuildError> xml = feedXml(site);
  REQUIRE(xml.has_value());
  CHECK(xml->find("<title>Tom &amp; Jerry</title>") != std::string::npos);
  CHECK(xml->find("<title>A &lt; B &amp; &quot;C&quot;</title>") !=
        std::string::npos);
  CHECK(xml->find("<summary type=\"text\">He said &apos;hi&apos; &amp; left."
                  "</summary>") != std::string::npos);
  CHECK(xml->find("<category term=\"a-b\"/>") != std::string::npos);
}

TEST_CASE("xmlEscape replaces invalid XML controls") {
  CHECK(xmlEscape("a\x01""b") == "a\xEF\xBF\xBD""b");
  CHECK(xmlEscape("a\tb\nc\rd") == "a\tb\nc\rd");
  CHECK(hasInvalidXmlControl("a\x01""b"));
  CHECK_FALSE(hasInvalidXmlControl("a\tb\nc\rd"));
  CHECK(hasInvalidXmlControl(std::string{"a\x7F", 2}) == false);
}

TEST_CASE("generateSitemap emits sorted pages with optional lastmod") {
  SiteConfig site = feedSite();
  Page second;
  second.path = "blog/second.html";
  second.date = "2026-11-08";
  Page first;
  first.path = "about.html";
  site.pages.push_back(second);
  site.pages.push_back(first);

  const std::expected<std::string, BuildError> xml = sitemapXml(site);
  REQUIRE(xml.has_value());
  CHECK(*xml == R"(<?xml version="1.0" encoding="utf-8"?>
<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">
  <url>
    <loc>https://example.com/about.html</loc>
  </url>
  <url>
    <loc>https://example.com/blog/second.html</loc>
    <lastmod>2026-11-08</lastmod>
  </url>
</urlset>
)");
}

TEST_CASE("disabled outputs refuse to generate") {
  SiteConfig site;
  site.title = "Blog";
  site.url = "https://example.com";
  CHECK_FALSE(feedXml(site).has_value());
  CHECK_FALSE(sitemapXml(site).has_value());
}

TEST_CASE("validateWebOutputs reports path collisions and missing entries") {
  SiteConfig site = feedSite();
  site.feed->path = "feed.xml";
  site.sitemap->path = "feed.xml";
  Page page;
  page.path = "feed.xml";
  site.pages.push_back(page);

  const std::vector<std::string> warnings = webWarnings(site);
  CHECK(!warnings.empty());
  bool collision = false;
  bool samePath = false;
  bool noEntries = false;
  for (const std::string &warning : warnings) {
    collision = collision || warning.find("collides with a page path") !=
                                 std::string::npos;
    samePath = samePath ||
               warning.find("feed path and sitemap path must differ") !=
                   std::string::npos;
    noEntries = noEntries ||
                warning.find("no collection entries are selected") !=
                    std::string::npos;
  }
  CHECK(collision);
  CHECK(samePath);
  CHECK(noEntries);
}

TEST_CASE("atomTimestamp keeps invalid dates unchanged") {
  CHECK(atomTimestamp("2026-11-08") == "2026-11-08T00:00:00Z");
  CHECK(atomTimestamp("not-a-date") == "not-a-date");
}

TEST_CASE("generateAtomFeed treats limit 0 as unlimited") {
  SiteConfig site = feedSite();
  site.feed->limit = 0;
  site.pages.push_back(entry("older", "blog/older.html", "Older",
                             "2026-11-01", "First post."));
  site.pages.push_back(entry("newer", "blog/newer.html", "Newer",
                             "2026-11-08", "Second post."));

  const std::expected<std::string, BuildError> xml = feedXml(site);
  REQUIRE(xml.has_value());
  CHECK(xml->find("blog/older.html") != std::string::npos);
  CHECK(xml->find("blog/newer.html") != std::string::npos);
}

TEST_CASE("generateAtomFeed uses entry authors when present") {
  SiteConfig site = feedSite();
  Page post = entry("post", "blog/post.html", "Post", "2026-11-01", "Summary.");
  post.author = "Entry Author";
  site.pages.push_back(post);

  const std::expected<std::string, BuildError> xml = feedXml(site);
  REQUIRE(xml.has_value());
  CHECK(xml->find("<author><name>Entry Author</name></author>") !=
        std::string::npos);
  CHECK(xml->find("<author><name>Jane Doe</name></author>") !=
        std::string::npos); // The feed itself credits the site author.
}

TEST_CASE("generated pages appear in the sitemap but not the feed") {
  SiteConfig site = feedSite();
  site.pages.push_back(entry("post", "blog/post.html", "Post", "2026-11-01",
                             "Summary."));

  Page term;
  term.path = "tags/alpha.html";
  term.kind = PageKind::TaxonomyTerm;
  term.title = "Alpha";
  site.pages.push_back(term);

  Page pagination;
  pagination.path = "blog/index.html";
  pagination.kind = PageKind::Pagination;
  pagination.title = "Posts - page 1 of 1";
  site.pages.push_back(pagination);

  const std::expected<std::string, BuildError> feed = feedXml(site);
  REQUIRE(feed.has_value());
  CHECK(feed->find("blog/post.html") != std::string::npos);
  CHECK(feed->find("tags/alpha.html") == std::string::npos);
  CHECK(feed->find("blog/index.html") == std::string::npos);

  const std::expected<std::string, BuildError> sitemap =
      sitemapXml(site);
  REQUIRE(sitemap.has_value());
  CHECK(*sitemap == R"(<?xml version="1.0" encoding="utf-8"?>
<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">
  <url>
    <loc>https://example.com/blog/index.html</loc>
  </url>
  <url>
    <loc>https://example.com/blog/post.html</loc>
    <lastmod>2026-11-01</lastmod>
  </url>
  <url>
    <loc>https://example.com/tags/alpha.html</loc>
  </url>
</urlset>
)");
}
