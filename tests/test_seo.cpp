// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "render/seo.hpp"
#include <doctest/doctest.h>
#include <string>

using namespace s3g;

namespace {

SiteConfig seoSite() {
  SiteConfig site;
  site.title = "My Blog";
  site.url = "https://example.com";
  site.language = "pt-BR";
  site.author = "Site Author";
  site.image = "https://example.com/og.png";
  return site;
}

Page postPage() {
  Page page;
  page.kind = PageKind::CollectionEntry;
  page.path = "blog/post.html";
  page.title = "Post";
  page.description = "Post description.";
  page.date = "2026-11-08";
  page.tags = {Tag{"Zeta", "zeta"}, Tag{"Alpha", "alpha"}};
  return page;
}

} // namespace

TEST_CASE("BlogPosting JSON-LD contains article fields in stable order") {
  const SiteConfig site = seoSite();
  const Page page = postPage();

  const std::string json = detail::generateJsonLd(page, site);
  CHECK(json.find("\"@type\": \"BlogPosting\"") != std::string::npos);
  CHECK(json.find("\"headline\": \"Post\"") != std::string::npos);
  CHECK(json.find("\"datePublished\": \"2026-11-08\"") != std::string::npos);
  CHECK(json.find("\"dateModified\": \"2026-11-08\"") != std::string::npos);
  CHECK(json.find("\"author\": {\"@type\": \"Person\", \"name\": \"Site "
                  "Author\"}") != std::string::npos);
  CHECK(json.find("\"publisher\": {\"@type\": \"Organization\", \"name\": "
                  "\"My Blog\", \"url\": \"https://example.com\", \"logo\": "
                  "\"https://example.com/og.png\"}") != std::string::npos);
  CHECK(json.find("\"url\": \"https://example.com/blog/post.html\"") !=
        std::string::npos);
  CHECK(json.find("\"mainEntityOfPage\": "
                  "\"https://example.com/blog/post.html\"") !=
        std::string::npos);
  CHECK(json.find("\"inLanguage\": \"pt-BR\"") != std::string::npos);
  CHECK(json.find("\"keywords\": \"Alpha, Zeta\"") != std::string::npos);
  CHECK(json.find("\"image\": \"https://example.com/og.png\"") !=
        std::string::npos);

  const size_t headline = json.find("\"headline\"");
  const size_t publisher = json.find("\"publisher\"");
  const size_t keywords = json.find("\"keywords\"");
  REQUIRE(headline != std::string::npos);
  REQUIRE(publisher != std::string::npos);
  REQUIRE(keywords != std::string::npos);
  CHECK(headline < publisher);
  CHECK(publisher < keywords);
}

TEST_CASE("entry author overrides the site author") {
  SiteConfig site = seoSite();
  Page page = postPage();
  page.author = "Entry Author";

  const std::string json = detail::generateJsonLd(page, site);
  CHECK(json.find("\"name\": \"Entry Author\"") != std::string::npos);
  CHECK(json.find("\"name\": \"Site Author\"") == std::string::npos);
  CHECK(detail::generateOpenGraph(page, site)
            .find("article:author\" content=\"Entry Author\"") !=
        std::string::npos);
}

TEST_CASE("standalone pages use WebPage JSON-LD without article fields") {
  const SiteConfig site = seoSite();
  Page page;
  page.path = "about.html";
  page.title = "About";
  page.description = "About us.";

  const std::string json = detail::generateJsonLd(page, site);
  CHECK(json.find("\"@type\": \"WebPage\"") != std::string::npos);
  CHECK(json.find("\"name\": \"About\"") != std::string::npos);
  CHECK(json.find("\"dateModified\"") == std::string::npos);
  CHECK(json.find("\"publisher\"") == std::string::npos);
  CHECK(json.find("\"headline\"") == std::string::npos);
}

TEST_CASE("taxonomy and pagination pages use CollectionPage JSON-LD") {
  const SiteConfig site = seoSite();
  Page page;
  page.path = "tags/cpp.html";
  page.title = "C++";
  page.kind = PageKind::TaxonomyTerm;

  const std::string terminology = detail::generateJsonLd(page, site);
  CHECK(terminology.find("\"@type\": \"CollectionPage\"") != std::string::npos);
  CHECK(terminology.find("\"isPartOf\": {\"@type\": \"WebSite\", \"name\": "
                         "\"My Blog\", \"url\": \"https://example.com\"}") !=
        std::string::npos);

  page.kind = PageKind::Pagination;
  CHECK(detail::generateJsonLd(page, site).find("\"@type\": "
                                                "\"CollectionPage\"") !=
        std::string::npos);
}

TEST_CASE("JSON-LD omits unavailable URL, author, image and keywords") {
  SiteConfig site;
  site.title = "Blog";
  Page page = postPage();
  page.tags.clear();

  const std::string json = detail::generateJsonLd(page, site);
  CHECK(json.find("\"url\"") == std::string::npos);
  CHECK(json.find("\"mainEntityOfPage\"") == std::string::npos);
  CHECK(json.find("\"author\"") == std::string::npos);
  CHECK(json.find("\"image\"") == std::string::npos);
  CHECK(json.find("\"keywords\"") == std::string::npos);
}

TEST_CASE("OpenGraph emits article metadata for entries") {
  const SiteConfig site = seoSite();
  const Page page = postPage();

  const std::string og = detail::generateOpenGraph(page, site);
  CHECK(og.find("og:title\" content=\"Post\"") != std::string::npos);
  CHECK(og.find("og:type\" content=\"article\"") != std::string::npos);
  CHECK(og.find("og:url\" content=\"https://example.com/blog/post.html\"") !=
        std::string::npos);
  CHECK(og.find("og:site_name\" content=\"My Blog\"") != std::string::npos);
  CHECK(og.find("og:locale\" content=\"pt_BR\"") != std::string::npos);
  CHECK(og.find("og:image\" content=\"https://example.com/og.png\"") !=
        std::string::npos);
  CHECK(og.find("article:published_time\" content=\"2026-11-08\"") !=
        std::string::npos);
  CHECK(og.find("article:modified_time\" content=\"2026-11-08\"") !=
        std::string::npos);
  const size_t alpha = og.find("article:tag\" content=\"Alpha\"");
  const size_t zeta = og.find("article:tag\" content=\"Zeta\"");
  REQUIRE(alpha != std::string::npos);
  REQUIRE(zeta != std::string::npos);
  CHECK(alpha < zeta);
}

TEST_CASE("OpenGraph uses website metadata for non-entry pages") {
  const SiteConfig site = seoSite();
  Page page;
  page.path = "about.html";
  page.title = "About";

  const std::string og = detail::generateOpenGraph(page, site);
  CHECK(og.find("og:type\" content=\"website\"") != std::string::npos);
  CHECK(og.find("article:") == std::string::npos);
}

TEST_CASE("OpenGraph escapes values for attributes") {
  SiteConfig site = seoSite();
  site.title = "Tom & Jerry";
  Page page;
  page.path = "about.html";
  page.title = "A < B \"quoted\"";
  page.description = "A & B";

  const std::string og = detail::generateOpenGraph(page, site);
  CHECK(og.find("content=\"A &lt; B &quot;quoted&quot;\"") != std::string::npos);
  CHECK(og.find("content=\"A &amp; B\"") != std::string::npos);
  CHECK(og.find("og:site_name\" content=\"Tom &amp; Jerry\"") !=
        std::string::npos);
}
