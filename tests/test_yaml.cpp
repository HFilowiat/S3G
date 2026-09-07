// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "TestDir.hpp"
#include "yaml.hpp"
#include <doctest/doctest.h>
#include <expected>
#include <map>
#include <string>
#include <string_view>

using namespace s3g;

namespace {
///@brief Parses YAML text written to a throwaway file
///@param contents Site config text
///@return The parsed SiteConfig, or std::nullopt on fail
std::expected<SiteConfig, s3g::BuildError> parse(std::string_view contents) {
  TestDir directory;
  writeTextFile(directory.file("config.yaml"), contents);
  return parseConfig(directory.file("config.yaml").string());
}

///@brief Asserts that parsing the passed YAML text fails
///@param name Short case description, logged on fail
///@param contents Site config text, expected to be rejected
void expectRejected(const std::string &name, std::string_view contents) {
  INFO(name);
  CHECK_FALSE(parse(contents));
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
  expectRejected("reserved slot name navbar", R"(title: x
slots:
  navbar:
    - snippet: a
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
)");
  expectRejected("reserved slot name navLinks", R"(title: x
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
        slots:
          navLinks:
            - snippet: b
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

// NOTE: The R"()" text blocks make this harder to read than it should be.
// TODO: Think about a more readable way of making these tests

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
  expectRejected("page not a mapping", R"(title: x
pages:
  - notamapping
)");

  expectRejected("page missing path", R"(title: x
pages:
  - title: t
    elements:
      - snippet: a
)");

  expectRejected("page missing title", R"(title: x
pages:
  - path: i.html
    elements:
      - snippet: a
)");

  expectRejected("page missing elements", R"(title: x
pages:
  - path: i.html
    title: t
)");

  expectRejected("empty elements", R"(title: x
pages:
  - path: i.html
    title: t
    elements: []
)");

  expectRejected("page path is empty", R"(title: x
pages:
  - path: ""
    title: t
    elements:
      - snippet: a
)");

  expectRejected("page path is absolute", R"(title: x
pages:
  - path: /index.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("page path contains ..", R"(title: x
pages:
  - path: ../index.html
    title: t
    elements:
      - snippet: a
)");

  expectRejected("page path contains .. inside", R"(title: x
pages:
  - path: sub/../index.html
    title: t
    elements:
      - snippet: a
)");
}

TEST_CASE("parseConfig rejects invalid elements") {
  expectRejected("element not a mapping", R"(title: x
pages:
  - path: i.html
    title: t
    elements:
      - notamapping
)");

  expectRejected("element missing snippet", R"(title: x
pages:
  - path: i.html
    title: t
    elements:
      - name: a
)");

  expectRejected("element value is a mapping", R"(title: x
pages:
  - path: i.html
    title: t
    elements:
      - snippet: a
        nested:
          deep: value
)");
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
