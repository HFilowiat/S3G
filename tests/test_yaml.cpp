// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "TestDir.hpp"
#include "config/yaml.hpp"
#include <doctest/doctest.h>
#include <expected>
#include <map>
#include <string>
#include <string_view>
#include <vector>

using namespace s3g;

namespace {
std::expected<SiteConfig, s3g::BuildError> parse(std::string_view contents,
                                                 bool includeDrafts = false) {
  TestDir directory;
  writeTextFile(directory.file("config.yaml"), contents);
  return parseConfig(directory.file("config.yaml").string(), includeDrafts);
}

void expectRejected(const std::string &name, std::string_view contents) {
  INFO(name);
  CHECK_FALSE(parse(contents));
}

std::string parseError(std::string_view contents) {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(contents);
  return site ? std::string{} : site.error().formatted();
}

std::string pageConfig(std::string_view pageBody) {
  return "title: x\npages:\n" + std::string{pageBody};
}

std::string elementConfig(std::string_view elementBody) {
  return pageConfig("  - path: i.html\n    title: t\n    elements:\n" +
                    std::string{elementBody});
}

std::string collectionConfig(std::string_view collectionBody) {
  return "title: x\ncollections:\n  posts:\n" + std::string{collectionBody} +
         "pages:\n  - path: i.html\n    title: t\n    elements:\n"
         "      - snippet: a\n";
}

std::string entryConfig(std::string_view entryBody) {
  return collectionConfig("    bodySnippet: proseContent\n"
                          "    permalink: blog/{slug}.html\n"
                          "    entries:\n" +
                          std::string{entryBody});
}

std::string paginationConfig(std::string_view paginateBody) {
  return collectionConfig("    bodySnippet: proseContent\n"
                          "    permalink: blog/{slug}.html\n"
                          "    paginate:\n" +
                          std::string{paginateBody});
}
} // namespace

TEST_CASE("parseConfig parses a full config") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: My Site
nav:
  - text: Home
    href: index.html
  - text: About
    href: about.html
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: card
        name: Hello
        slots:
          items:
            - snippet: item
              label: First
)");
  REQUIRE(site.has_value());

  CHECK(site->title == "My Site");
  REQUIRE(site->nav.size() == 2);
  CHECK(site->nav[0].text == "Home");
  CHECK(site->nav[1].text == "About");

  REQUIRE(site->pages.size() == 1);
  const Page &page = site->pages[0];
  CHECK(page.path == "index.html");
  CHECK(page.title == "Home");
  REQUIRE(page.elements.size() == 1);

  const Element &element = page.elements[0];
  CHECK(element.snippet == "card");
  CHECK(element.values.at("name") == "Hello");
  REQUIRE(element.slots.contains("items"));
  REQUIRE(element.slots.at("items").size() == 1);
  CHECK(element.slots.at("items")[0].snippet == "item");
  CHECK(element.slots.at("items")[0].values.at("label") == "First");
}

TEST_CASE("parseConfig parses slots on elements, pages and the site") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Site
slots:
  footer:
    - snippet: note
      text: shared
pages:
  - path: index.html
    title: Home
    slots:
      banner:
        - snippet: note
          text: shell
    elements:
      - snippet: card
        slots:
          inner:
            - snippet: note
              text: nested
)");
  REQUIRE(site.has_value());

  REQUIRE(site->slots.contains("footer"));
  REQUIRE(site->slots.at("footer").size() == 1);
  CHECK(site->slots.at("footer")[0].snippet == "note");
  CHECK(site->slots.at("footer")[0].values.at("text") == "shared");

  REQUIRE(site->pages[0].slots.contains("banner"));
  REQUIRE(site->pages[0].slots.at("banner").size() == 1);
  CHECK(site->pages[0].slots.at("banner")[0].values.at("text") == "shell");

  const Element &card = site->pages[0].elements[0];
  REQUIRE(card.slots.contains("inner"));
  REQUIRE(card.slots.at("inner").size() == 1);
  CHECK(card.slots.at("inner")[0].values.at("text") == "nested");
}

TEST_CASE("parseConfig rejects invalid slots") {
  expectRejected("reserved slot name body", R"(title: x
pages:
  - path: i.html
    title: t
    slots:
      body:
        - snippet: a
)");
  expectRejected("slots not a mapping", R"(title: x
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
        slots: notalist
)");
  expectRejected("slot not a list", R"(title: x
pages:
  - path: i.html
    title: t
    slots:
      banner: notalist
)");
}


TEST_CASE("parseConfig casts scalar values to strings") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Site
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: card
        count: 12
        ratio: 1.0
        visible: true
)");
  REQUIRE(site.has_value());

  const std::map<std::string, std::string> &values =
      site->pages[0].elements[0].values;

  CHECK(values.at("count") == "12");
  CHECK(values.at("ratio") == "1");
  CHECK(values.at("visible") == "true");
}

TEST_CASE("parseConfig keeps custom page fields as template values") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Site
pages:
  - path: index.html
    title: Home
    author: Alice
    year: 2026
    elements:
      - snippet: card
)");
  REQUIRE(site.has_value());

  const std::map<std::string, std::string> &values = site->pages[0].values;
  REQUIRE(values.size() == 2);
  CHECK(values.at("author") == "Alice");
  CHECK(values.at("year") == "2026");
}

TEST_CASE("parseConfig rejects non-scalar custom page fields") {
  expectRejected("mapping page field", R"(title: Site
pages:
  - path: index.html
    title: Home
    author:
      name: Alice
    elements:
      - snippet: card
)");

  expectRejected("list page field", R"(title: Site
pages:
  - path: index.html
    title: Home
    tags:
      - one
      - two
    elements:
      - snippet: card
)");
}

TEST_CASE("parseConfig allows missing nav") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Site
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: a
)");
  REQUIRE(site.has_value());
  CHECK(site->nav.empty());
}

TEST_CASE("parseConfig rejects invalid config keys") {

  expectRejected("unknown config key", R"(title: x
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
bogus: 1
)");

  expectRejected("missing title", R"(pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("title not a string", R"(title: [1, 2]
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("missing pages", R"(title: x
)");

  expectRejected("empty pages", R"(title: x
pages: []
)");

  expectRejected("nav not a list", R"(title: x
nav: Home
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");
}

TEST_CASE("parseConfig rejects invalid pages") {
  expectRejected("page not a mapping", pageConfig("  - notamapping\n"));

  expectRejected("page missing path", pageConfig(R"(  - title: t
    elements:
      - snippet: a
)"));

  expectRejected("page missing title", pageConfig(R"(  - path: i.html
    elements:
      - snippet: a
)"));

  expectRejected("page missing elements", pageConfig(R"(  - path: i.html
    title: t
)"));

  expectRejected("empty elements", pageConfig(R"(  - path: i.html
    title: t
    elements: []
)"));

  expectRejected("page path is empty", pageConfig(R"(  - path: ""
    title: t
    elements:
      - snippet: a
)"));

  expectRejected("page path is absolute", pageConfig(R"(  - path: /index.html
    title: t
    elements:
      - snippet: a
)"));

  expectRejected("page path contains ..", pageConfig(R"(  - path: ../index.html
    title: t
    elements:
      - snippet: a
)"));

  expectRejected("page path contains .. inside", pageConfig(R"(  - path: sub/../index.html
    title: t
    elements:
      - snippet: a
)"));
}
TEST_CASE("parseConfig rejects invalid elements") {
  expectRejected("element not a mapping",
                 elementConfig("      - notamapping\n"));

  expectRejected("element missing snippet", elementConfig(R"(      - name: a
)"));

  expectRejected("element value is a mapping", elementConfig(R"(      - snippet: a
        nested:
          deep: value
)"));
}

TEST_CASE("parseConfig rejects invalid nav entries") {
  expectRejected("nav entry not a mapping", R"(title: x
nav:
  - notamapping
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("nav entry wrong keys", R"(title: x
nav:
  - text: Home
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");
}

TEST_CASE("parseConfig rejects invalid YAML") {
  expectRejected("unterminated flow sequence", R"(title: [unclosed)");
}

TEST_CASE("parseConfig on missing file") {
  TestDir directory;
  const std::expected<SiteConfig, s3g::BuildError> site =
      parseConfig(directory.file("missing.yaml").string());
  CHECK_FALSE(site.has_value());
}

TEST_CASE("parseConfig accepts nested relative page paths") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Site
pages:
  - path: docs/index.html
    title: Docs
    elements:
      - snippet: a
)");
  REQUIRE(site.has_value());
  CHECK(site->pages[0].path == "docs/index.html");
}

TEST_CASE("parseConfig parses site url and page metadata") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: My Site
url: https://example.com
pages:
  - path: index.html
    title: Home
    date: 2026-08-11
    description: The homepage.
    elements:
      - snippet: card
)");

  REQUIRE(site.has_value());

  CHECK(site->url == "https://example.com");

  REQUIRE(site->pages.size() == 1);

  CHECK(site->pages[0].date == "2026-08-11");
  CHECK(site->pages[0].description == "The homepage.");
}

TEST_CASE("parseConfig leaves url, date and description empty when omitted") {

  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: My Site
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: card
)");

  REQUIRE(site.has_value());

  CHECK(site->url.empty());
  CHECK(site->pages[0].date.empty());
  CHECK(site->pages[0].description.empty());
}

TEST_CASE("parseConfig rejects invalid url and page metadata") {

  expectRejected("url not a string", R"(title: x
url: [1, 2]
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("page date not a string", R"(title: x
pages:
  - path: i.html
    title: t
    date: [1]
    elements:
      - snippet: a
)");

  expectRejected("page description not a string", R"(title: x
pages:
  - path: i.html
    title: t
    description: [1]
    elements:
      - snippet: a
)");

  expectRejected("page date is a number", R"(title: x
pages:
  - path: i.html
    title: t
    date: 123
    elements:
      - snippet: a
)");

  expectRejected("page description is a boolean", R"(title: x
pages:
  - path: i.html
    title: t
    description: true
    elements:
      - snippet: a
)");
}

TEST_CASE("parseConfig parses lists") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Site
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: card
        lists:
          posts:
            - data:
                title: Hello
            - name: Post Two
              data:
                title: World
          tags:
            - data:
                label: C++
)");
  REQUIRE(site.has_value());

  REQUIRE(site->pages.size() == 1);
  REQUIRE(site->pages[0].elements.size() == 1);

  const Element &element = site->pages[0].elements[0];
  REQUIRE(element.lists.has_value());

  const auto &lists = *element.lists;
  REQUIRE(lists.size() == 2);
  REQUIRE(lists.at("posts").size() == 2);
  CHECK(lists.at("posts")[0].data.at("title") == "Hello");
  CHECK(lists.at("posts")[0].name.empty());
  CHECK(lists.at("posts")[1].name == "Post Two");
  CHECK(lists.at("posts")[1].data.at("title") == "World");

  REQUIRE(lists.at("tags").size() == 1);
  CHECK(lists.at("tags")[0].data.at("label") == "C++");
}

TEST_CASE("parseConfig keeps empty list names") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Site
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: card
        lists:
          empty: []
)");
  REQUIRE(site.has_value());

  // Names of empty lists survive so soundness checking can match {{#each}}
  // references against them; the renderer treats them as empty.
  const Element &element = site->pages[0].elements[0];
  REQUIRE(element.lists.has_value());
  REQUIRE(element.lists->contains("empty"));
  CHECK(element.lists->at("empty").empty());
}

TEST_CASE("parseConfig rejects invalid lists") {
  expectRejected("lists not a mapping", R"(title: x
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
        lists: notalist
)");

  expectRejected("list value not an array", R"(title: x
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
        lists:
          posts: notalist
)");
}

TEST_CASE("parseConfig parses element from field") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Site
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: prose
        from: content/intro.md
)");
  REQUIRE(site.has_value());
  const Element &element = site->pages[0].elements[0];
  REQUIRE(element.from.has_value());

  CHECK(*element.from == "content/intro.md");
}

TEST_CASE("parseConfig parses nested relative from path") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Site
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: prose
        from: prose/about/reading.md
)");
  REQUIRE(site.has_value());

  CHECK(*site->pages[0].elements[0].from == "prose/about/reading.md");
}

TEST_CASE("parseConfig rejects from not a string") {
  expectRejected("from not a string", R"(title: x
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
        from: [1, 2]
)");
}

TEST_CASE("parseConfig rejects from with absolute path") {
  expectRejected("from absolute path", R"(title: x
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
        from: /etc/passwd
)");
}

TEST_CASE("parseConfig rejects from with dotdot") {
  expectRejected("from with ..", R"(title: x
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
        from: ../secret.md
)");
}

TEST_CASE("parseConfig rejects from with dotdot inside") {
  expectRejected("from with .. inside", R"(title: x
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
        from: sub/../../x.md
)");
}

TEST_CASE("parseConfig omits from when absent") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Site
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: card
)");
  REQUIRE(site.has_value());

  CHECK_FALSE(site->pages[0].elements[0].from.has_value());
}

TEST_CASE("parseConfig parses site metadata") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Blog
url: https://example.com/
language: de
author: Jane Doe
description: Notes on C++.
dateFormat: "{day} {monthName} {year}"
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: a
)");
  REQUIRE(site.has_value());

  CHECK(site->language == "de");
  CHECK(site->author == "Jane Doe");
  CHECK(site->description == "Notes on C++.");
  CHECK(site->dateFormat == "{day} {monthName} {year}");
}

TEST_CASE("parseConfig defaults site metadata") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Blog
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: a
)");
  REQUIRE(site.has_value());

  CHECK(site->language == "en");
  CHECK(site->author.empty());
  CHECK(site->description.empty());
  CHECK(site->dateFormat == "{day} {monthName} {year}");
}

TEST_CASE("parseConfig parses and expands a minimal collection") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Blog
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First post.
        from: hello.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)");
  REQUIRE(site.has_value());

  REQUIRE(site->collections.size() == 1);
  const Collection &collection = site->collections[0];
  CHECK(collection.name == "posts");
  CHECK(collection.layout == "page");
  CHECK(collection.bodySnippet == "proseContent");
  CHECK(collection.permalink == "blog/{slug}.html");
  CHECK(collection.sort == CollectionSort::Config);
  REQUIRE(collection.entries.size() == 1);
  CHECK(collection.entries[0].slug == "hello");

  REQUIRE(site->pages.size() == 2);
  const Page &entry = site->pages[1];
  CHECK(entry.path == "blog/hello.html");
  CHECK(entry.kind == PageKind::CollectionEntry);
  CHECK(entry.collection == "posts");
  CHECK(entry.slug == "hello");
  CHECK(entry.date == "2026-11-01");
  CHECK(entry.description == "First post.");
  CHECK(entry.summary == "First post.");
}

TEST_CASE("parseConfig parses collection layout and sort") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Blog
collections:
  posts:
    layout: post
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    sort: date-desc
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First post.
        from: hello.md
        layout: post-wide
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)");
  REQUIRE(site.has_value());

  CHECK(site->collections[0].layout == "post");
  CHECK(site->collections[0].sort == CollectionSort::DateDesc);
  CHECK(site->pages[1].layout == "post-wide");
}

TEST_CASE("parseConfig parses collection entry metadata") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Blog
author: Site Author
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First post.
        summary: Short.
        author: Entry Author
        tags: [Static Sites, cpp]
        byline: Alice
        from: hello.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)");
  REQUIRE(site.has_value());

  const Page &entry = site->pages[1];
  CHECK(entry.summary == "Short.");
  CHECK(entry.author == "Entry Author");
  CHECK(entry.values.at("byline") == "Alice");
  REQUIRE(entry.tags.size() == 2);
  CHECK(entry.tags[0].name == "Static Sites");
  CHECK(entry.tags[0].slug == "static-sites");
  CHECK(entry.tags[1].slug == "cpp");
}

TEST_CASE("parseConfig uses site author when entry author is omitted") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Blog
author: Site Author
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First post.
        from: hello.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)");
  REQUIRE(site.has_value());
  CHECK(site->pages[1].author == "Site Author");
}

TEST_CASE("parseConfig accepts an explicit collection entry path") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Blog
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries:
      - slug: hello
        path: custom/hello.html
        title: Hello
        date: 2026-11-01
        description: First post.
        from: hello.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)");
  REQUIRE(site.has_value());
  CHECK(site->pages[1].path == "custom/hello.html");
}

TEST_CASE("parseConfig filters collection drafts") {
  const std::string config = R"(
title: Blog
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries:
      - slug: published
        title: Published
        date: 2026-11-01
        description: Published.
        from: published.md
      - slug: secret
        title: Secret
        date: 2026-11-02
        description: Draft.
        draft: true
        from: secret.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)";

  const std::expected<SiteConfig, s3g::BuildError> withoutDrafts = parse(config);
  REQUIRE(withoutDrafts.has_value());
  REQUIRE(withoutDrafts->pages.size() == 2);
  CHECK(withoutDrafts->pages[1].slug == "published");

  const std::expected<SiteConfig, s3g::BuildError> withDrafts =
      parse(config, true);
  REQUIRE(withDrafts.has_value());
  REQUIRE(withDrafts->pages.size() == 3);
  CHECK(withDrafts->pages[2].slug == "secret");
  CHECK(withDrafts->pages[2].draft);
}

TEST_CASE("parseConfig rejects invalid collections") {
  expectRejected("collection not a mapping", R"(title: x
collections:
  posts: nope
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("unknown collection key", collectionConfig(R"(    bodySnippet: proseContent
    permalink: blog/{slug}.html
    bogus: true
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
)"));

  expectRejected("missing bodySnippet", collectionConfig(R"(    permalink: blog/{slug}.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
)"));

  expectRejected("missing permalink", collectionConfig(R"(    bodySnippet: proseContent
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
)"));

  expectRejected("missing entries", collectionConfig(R"(    bodySnippet: proseContent
    permalink: blog/{slug}.html
)"));

  expectRejected("empty entries", collectionConfig(R"(    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries: []
)"));

  expectRejected("unknown sort", collectionConfig(R"(    bodySnippet: proseContent
    permalink: blog/{slug}.html
    sort: sideways
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
)"));
}

TEST_CASE("parseConfig rejects invalid collection entries") {
  expectRejected("missing title", entryConfig(R"(      - slug: hello
        date: 2026-11-01
        description: First.
        from: hello.md
)"));

  expectRejected("missing date", entryConfig(R"(      - slug: hello
        title: Hello
        description: First.
        from: hello.md
)"));

  expectRejected("missing description", entryConfig(R"(      - slug: hello
        title: Hello
        date: 2026-11-01
        from: hello.md
)"));

  expectRejected("from and elements", entryConfig(R"(      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
        elements:
          - snippet: card
)"));

  expectRejected("neither from nor elements", entryConfig(R"(      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
)"));

  expectRejected("invalid date", entryConfig(R"(      - slug: hello
        title: Hello
        date: 2026-13-01
        description: First.
        from: hello.md
)"));

  expectRejected("invalid tag type", entryConfig(R"(      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        tags: [one, 2]
        from: hello.md
)"));

  expectRejected("empty normalized tag", entryConfig(R"(      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        tags: ["!!!"]
        from: hello.md
)"));

  expectRejected("invalid slug characters", entryConfig(R"(      - slug: hello/world
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
)"));

  expectRejected("non-scalar extra entry key", entryConfig(R"(      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        meta:
          deep: value
        from: hello.md
)"));
}

TEST_CASE("parseConfig rejects duplicate collection entries") {
  expectRejected("duplicate slug", R"(title: x
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: one.md
      - slug: hello
        title: Again
        date: 2026-11-02
        description: Second.
        from: two.md
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("duplicate expanded path", R"(title: x
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/static.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: one.md
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");
}

TEST_CASE("parseConfig rejects reserved collection names") {
  expectRejected("reserved collection name", R"(title: x
collections:
  tags:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");
}

TEST_CASE("parseConfig rejects invalid date formats") {
  expectRejected("unknown date token", R"(title: x
dateFormat: "{foo}"
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("empty date token", R"(title: x
dateFormat: "{}"
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("empty language", R"(title: x
language: ""
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");
}

TEST_CASE("parseConfig reports the first invalid config field") {
  CHECK(parseError(R"(title: [1]
language: 5
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)") == "invalid config: config requires string key 'title'");

  CHECK(parseError(R"(title: x
language: 5
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)") == "invalid config: config key 'language' must be a string");

  CHECK(parseError(R"(title: x
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
bogus: 1
)") == "invalid config: unknown config key 'bogus'");
}

TEST_CASE("parseConfig reports the first invalid collection entry field") {
  CHECK(parseError(R"(title: x
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        from: hello.md
)") == "invalid config: collection 'posts': collection entry requires string "
         "key 'description'");

  CHECK(parseError(R"(title: x
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
        draft: nope
)") ==
        "invalid config: collection 'posts': entry key 'draft' must be a "
        "boolean");
}

TEST_CASE("parseConfig parses feed, sitemap and image settings") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Blog
url: https://example.com
author: Jane Doe
image: https://example.com/social.png
feed:
  path: ./atom.xml
  limit: 5
  collections: [posts]
sitemap:
  path: map.xml
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)");
  REQUIRE(site.has_value());

  CHECK(site->image == "https://example.com/social.png");
  REQUIRE(site->feed.has_value());
  CHECK(site->feed->path == "atom.xml");
  CHECK(site->feed->limit == 5);
  CHECK(site->feed->collections == std::vector<std::string>{"posts"});
  REQUIRE(site->sitemap.has_value());
  CHECK(site->sitemap->path == "map.xml");
}

TEST_CASE("parseConfig applies feed and sitemap defaults") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Blog
url: https://example.com
author: Jane Doe
feed: {}
sitemap: {}
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)");
  REQUIRE(site.has_value());

  REQUIRE(site->feed.has_value());
  CHECK(site->feed->path == "feed.xml");
  CHECK(site->feed->limit == 20);
  CHECK(site->feed->collections.empty());
  REQUIRE(site->sitemap.has_value());
  CHECK(site->sitemap->path == "sitemap.xml");
  CHECK_FALSE(site->feed->path.empty());
}

TEST_CASE("parseConfig rejects invalid feed and sitemap mappings") {
  expectRejected("feed not a mapping", R"(title: x
feed: []
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("sitemap not a mapping", R"(title: x
sitemap: text
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("unknown feed key", R"(title: x
feed:
  path: feed.xml
  bogus: 1
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("unknown sitemap key", R"(title: x
sitemap:
  path: sitemap.xml
  lastmod: true
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  CHECK(parseError(R"(title: x
feed: []
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)") == "invalid config: config key 'feed' must be a mapping");

  CHECK(parseError(R"(title: x
sitemap: text
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)") == "invalid config: config key 'sitemap' must be a mapping");

  CHECK(parseError(R"(title: x
feed:
  bogus: 1
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)") == "invalid config: unknown feed key 'bogus'");

  CHECK(parseError(R"(title: x
sitemap:
  bogus: 1
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)") == "invalid config: unknown sitemap key 'bogus'");
}

TEST_CASE("parseConfig rejects invalid feed and sitemap values") {
  expectRejected("feed path not a string", R"(title: x
feed:
  path: 5
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("empty feed path", R"(title: x
feed:
  path: ""
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("absolute feed path", R"(title: x
feed:
  path: /feed.xml
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("traversing feed path", R"(title: x
feed:
  path: ../feed.xml
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("non-xml feed path", R"(title: x
feed:
  path: feed.txt
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("negative feed limit", R"(title: x
feed:
  limit: -2
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("fractional feed limit", R"(title: x
feed:
  limit: 1.5
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("string feed limit", R"(title: x
feed:
  limit: all
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("feed collections not a list", R"(title: x
feed:
  collections: posts
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("empty feed collections", R"(title: x
feed:
  collections: []
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("non-string feed collection", R"(title: x
feed:
  collections: [1]
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("sitemap path not a string", R"(title: x
sitemap:
  path: 5
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("empty sitemap path", R"(title: x
sitemap:
  path: ""
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("absolute sitemap path", R"(title: x
sitemap:
  path: /sitemap.xml
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("non-xml sitemap path", R"(title: x
sitemap:
  path: sitemap.txt
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");

  CHECK(parseError(R"(title: x
feed:
  path: feed.txt
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)") == "invalid config: feed path must end in .xml");

  CHECK(parseError(R"(title: x
sitemap:
  path: /sitemap.xml
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)") == "invalid config: sitemap path must be relative");
}

TEST_CASE("parseConfig validates feed collections against declared collections") {
  CHECK(parseError(R"(title: Blog
url: https://example.com
author: Jane
feed:
  collections: [notes]
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)") == "invalid config: feed collection 'notes' does not exist");
}

TEST_CASE("parseConfig enforces feed and sitemap URL rules") {
  const std::string posts = R"(collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)";

  CHECK(parseError("title: Blog\nauthor: Jane\nfeed: {}\n" + posts) ==
        "invalid config: feed: url must not be empty");
  CHECK(parseError("title: Blog\nurl: /relative\nauthor: Jane\nfeed: {}\n" +
                   posts) ==
        "invalid config: feed: url must be an absolute http or https URL");
  CHECK(parseError("title: Blog\nurl: https://example.com/?q=1\nauthor: "
                   "Jane\nfeed: {}\n" +
                   posts) ==
        "invalid config: feed: url must not contain a query or fragment");
  CHECK(parseError("title: Blog\nurl: https://example.com/#top\nauthor: "
                   "Jane\nfeed: {}\n" +
                   posts) ==
        "invalid config: feed: url must not contain a query or fragment");
  CHECK(parseError("title: Blog\nurl: https://example.com\nfeed: {}\n" +
                   posts) ==
        "invalid config: feed: site author must not be empty");

  CHECK(parseError("title: Blog\nurl: example.com\nsitemap: {}\n" + posts) ==
        "invalid config: sitemap: url must be an absolute http or https URL");
  CHECK(parseError("title: Blog\nsitemap: {}\n" + posts) ==
        "invalid config: sitemap: url must not be empty");
}

TEST_CASE("parseConfig validates the site image URL") {
  CHECK(parseError(R"(title: Blog
image: social.png
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)") == "invalid config: config key 'image' must be an absolute http or https "
        "URL");

  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(title: Blog
image: https://example.com/social.png?size=large#preview
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)");
  REQUIRE(site.has_value());
  CHECK(site->image ==
        "https://example.com/social.png?size=large#preview");
}

TEST_CASE("parseConfig enforces feed and sitemap output paths") {
  const std::string collections = R"(collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
)";

  CHECK(parseError("title: Blog\nurl: https://example.com\nauthor: Jane\n"
                   "feed: {}\n" +
                   collections +
                   R"(pages:
  - path: feed.xml
    title: Home
    elements:
      - snippet: list
)") == "invalid config: feed: path 'feed.xml' collides with a page path");

  CHECK(parseError("title: Blog\nurl: https://example.com\n"
                   "sitemap: {}\n" +
                   collections +
                   R"(pages:
  - path: sitemap.xml
    title: Home
    elements:
      - snippet: list
)") ==
        "invalid config: sitemap: path 'sitemap.xml' collides with a page "
        "path");

  CHECK(parseError("title: Blog\nurl: https://example.com\nauthor: Jane\n"
                   "feed: {}\nsitemap:\n  path: feed.xml\n" +
                   collections +
                   R"(pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)") == "invalid config: feed path and sitemap path must differ");
}

TEST_CASE("parseConfig requires published entries for a feed") {
  const std::string draftSite = R"(
title: Blog
url: https://example.com
author: Jane
feed: {}
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries:
      - slug: secret
        title: Secret
        date: 2026-11-01
        description: Draft.
        from: secret.md
        draft: true
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)";
  CHECK(parseError(draftSite) ==
        "invalid config: feed: no collection entries are selected");

  const std::expected<SiteConfig, s3g::BuildError> published =
      parse(draftSite, true);
  REQUIRE(published.has_value());
  REQUIRE(published->feed.has_value());
}

TEST_CASE("parseConfig parses taxonomies, related and pagination") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Blog
taxonomies:
  tags:
    collections: [posts]
    permalink: tags/{term}.html
    layout: tag
    title: "Posts tagged {term}"
    description: "All posts tagged {term}."
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    sort: date-desc
    related: 2
    paginate:
      pageSize: 1
      firstPath: blog/index.html
      permalink: blog/page/{page}.html
      layout: postList
      title: "Posts - page {page} of {totalPages}"
      description: "Page {page}."
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First post.
        tags: [Static Sites]
        from: hello.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)");
  REQUIRE(site.has_value());

  REQUIRE(site->taxonomies.size() == 1);
  const TaxonomyConfig &taxonomy = site->taxonomies[0];
  CHECK(taxonomy.name == "tags");
  CHECK(taxonomy.collections == std::vector<std::string>{"posts"});
  CHECK(taxonomy.permalink == "tags/{term}.html");
  CHECK(taxonomy.layout == "tag");
  CHECK(taxonomy.title == "Posts tagged {term}");
  CHECK(taxonomy.description == "All posts tagged {term}.");

  REQUIRE(site->collections.size() == 1);
  CHECK(site->collections[0].related == 2);
  REQUIRE(site->collections[0].paginate.has_value());
  const PaginationConfig &pagination = *site->collections[0].paginate;
  CHECK(pagination.pageSize == 1);
  CHECK(pagination.firstPath == "blog/index.html");
  CHECK(pagination.permalink == "blog/page/{page}.html");
  CHECK(pagination.layout == "postList");
  CHECK(pagination.title == "Posts - page {page} of {totalPages}");
  CHECK(pagination.description == "Page {page}.");

  // Standalone, entry, taxonomy term, then pagination pages.
  REQUIRE(site->pages.size() == 4);
  CHECK(site->pages[0].path == "index.html");
  CHECK(site->pages[1].kind == PageKind::CollectionEntry);
  CHECK(site->pages[2].kind == PageKind::TaxonomyTerm);
  CHECK(site->pages[2].path == "tags/static-sites.html");
  CHECK(site->pages[3].kind == PageKind::Pagination);
  CHECK(site->pages[3].path == "blog/index.html");
}

TEST_CASE("parseConfig applies taxonomy and pagination defaults") {
  const std::expected<SiteConfig, s3g::BuildError> site = parse(R"(
title: Blog
taxonomies:
  tags:
    collections: [posts]
    permalink: tags/{term}.html
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    paginate:
      pageSize: 2
      firstPath: blog/index.html
      permalink: blog/page/{page}.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First post.
        tags: [Static Sites]
        from: hello.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)");
  REQUIRE(site.has_value());
  REQUIRE(site->taxonomies.size() == 1);
  CHECK(site->taxonomies[0].layout == "tag");
  CHECK(site->taxonomies[0].title == "{term}");
  CHECK(site->taxonomies[0].description.empty());
  REQUIRE(site->collections[0].paginate.has_value());
  CHECK(site->collections[0].paginate->layout == "postList");
  CHECK(site->collections[0].paginate->title.empty());
  CHECK(site->collections[0].paginate->description.empty());
  CHECK(site->pages[2].title == "Static Sites");
  CHECK(site->pages[3].title == "posts — page 1 of 1");
}

TEST_CASE("parseConfig rejects invalid taxonomies") {
  const std::string collection = R"(
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)";

  expectRejected("taxonomies not a mapping", "title: Blog\ntaxonomies: []\n" +
                                                  collection);
  expectRejected("taxonomy not a mapping", R"(title: Blog
taxonomies:
  tags: nope
)" + collection);
  expectRejected("unknown taxonomy key", R"(title: Blog
taxonomies:
  tags:
    collections: [posts]
    permalink: tags/{term}.html
    bogus: true
)" + collection);
  expectRejected("missing collections", R"(title: Blog
taxonomies:
  tags:
    permalink: tags/{term}.html
)" + collection);
  expectRejected("empty collections", R"(title: Blog
taxonomies:
  tags:
    collections: []
    permalink: tags/{term}.html
)" + collection);
  expectRejected("unknown collection", R"(title: Blog
taxonomies:
  tags:
    collections: [missing]
    permalink: tags/{term}.html
)" + collection);
  expectRejected("missing permalink", R"(title: Blog
taxonomies:
  tags:
    collections: [posts]
)" + collection);
  expectRejected("permalink without term", R"(title: Blog
taxonomies:
  tags:
    collections: [posts]
    permalink: tags/index.html
)" + collection);
  expectRejected("unknown permalink token", R"(title: Blog
taxonomies:
  tags:
    collections: [posts]
    permalink: tags/{unknown}.html
)" + collection);
  expectRejected("unknown title token", R"(title: Blog
taxonomies:
  tags:
    collections: [posts]
    permalink: tags/{term}.html
    title: "{bogus}"
)" + collection);
  expectRejected("empty layout", R"(title: Blog
taxonomies:
  tags:
    collections: [posts]
    permalink: tags/{term}.html
    layout: ""
)" + collection);
  expectRejected("empty title", R"(title: Blog
taxonomies:
  tags:
    collections: [posts]
    permalink: tags/{term}.html
    title: ""
)" + collection);
  expectRejected("nav collision", R"(title: Blog
taxonomies:
  nav:
    collections: [posts]
    permalink: tags/{term}.html
)" + collection);
  expectRejected("collection name collision", R"(title: Blog
taxonomies:
  posts:
    collections: [posts]
    permalink: tags/{term}.html
)" + collection);
}

TEST_CASE("parseConfig rejects invalid pagination") {
  const std::string tail = R"(    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)";

  expectRejected("pagination not a mapping",
                 "title: Blog\ncollections:\n  posts:\n"
                 "    paginate: nope\n" +
                     tail);
  expectRejected("unknown pagination key",
                 paginationConfig(R"(      pageSize: 1
      firstPath: blog/index.html
      permalink: blog/page/{page}.html
      bogus: true
)"));
  expectRejected("missing pageSize", paginationConfig(R"(      firstPath: blog/index.html
      permalink: blog/page/{page}.html
)"));
  expectRejected("zero pageSize", paginationConfig(R"(      pageSize: 0
      firstPath: blog/index.html
      permalink: blog/page/{page}.html
)"));
  expectRejected("missing firstPath", paginationConfig(R"(      pageSize: 1
      permalink: blog/page/{page}.html
)"));
  expectRejected("invalid firstPath", paginationConfig(R"(      pageSize: 1
      firstPath: ../index.html
      permalink: blog/page/{page}.html
)"));
  expectRejected("missing permalink", paginationConfig(R"(      pageSize: 1
      firstPath: blog/index.html
)"));
  expectRejected("permalink without page", paginationConfig(R"(      pageSize: 1
      firstPath: blog/index.html
      permalink: blog/index-{collection}.html
)"));
  expectRejected("unknown pagination title token", paginationConfig(R"(      pageSize: 1
      firstPath: blog/index.html
      permalink: blog/page/{page}.html
      title: "{bogus}"
)"));
  expectRejected("empty pagination layout", paginationConfig(R"(      pageSize: 1
      firstPath: blog/index.html
      permalink: blog/page/{page}.html
      layout: ""
)"));

  CHECK(parseError(R"(title: Blog
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    paginate:
      pageSize: 1
      firstPath: blog/hello.html
      permalink: blog/page/{page}.html
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)") == "invalid config: collection 'posts': paginate.firstPath "
        "'blog/hello.html' collides with an existing page; remove the page or "
        "change paginate.firstPath");
  CHECK(parseError("title: Blog\ncollections:\n  posts:\n    bodySnippet: "
                   "proseContent\n    permalink: blog/{slug}.html\n"
                   "    paginate:\n      pageSize: 1\n      firstPath: "
                   "index.html\n      permalink: blog/page/{page}.html\n" +
                   tail)
            .find("remove the page or change paginate.firstPath") !=
        std::string::npos);
}

TEST_CASE("parseConfig rejects invalid related counts") {
  expectRejected("negative related", R"(title: Blog
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    related: -1
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)");
  expectRejected("fractional related", R"(title: Blog
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    related: 1.5
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First.
        from: hello.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)");
}

TEST_CASE("parseConfigWithGraph returns a matching graph") {
  TestDir directory;
  writeTextFile(directory.file("config.yaml"), R"(
title: Blog
url: https://example.com
author: Author
feed: {}
sitemap: {}
taxonomies:
  tags:
    collections: [posts]
    permalink: tags/{term}.html
collections:
  posts:
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    sort: date-desc
    entries:
      - slug: hello
        title: Hello
        date: 2026-11-01
        description: First post.
        tags: [Static Sites]
        from: hello.md
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: list
)");

  const std::expected<ParsedSite, BuildError> parsed =
      parseConfigWithGraph(directory.file("config.yaml").string());
  REQUIRE(parsed.has_value());

  const SiteConfig &site = *parsed->site;
  REQUIRE(site.pages.size() == 3);
  CHECK(parsed->graph.pagePaths().size() == site.pages.size());
  CHECK(parsed->graph.page("blog/hello.html") != nullptr);
  CHECK(parsed->graph.feedEntries().size() == 1);
  CHECK(parsed->graph.sitemapPages().size() == site.pages.size());
  CHECK(parsed->graph.termPath("tags", "static-sites") ==
        "tags/static-sites.html");
}
