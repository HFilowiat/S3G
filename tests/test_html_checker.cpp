// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "html_checker.hpp"
#include <doctest/doctest.h>
#include <string>

TEST_CASE("html-lang: detects missing lang") {
  std::string html =
      "<html><head><title>T</title></head><body></body></html>";
  auto issues = checkAccessibility(html, "test.html");
  bool found = false;
  for (const auto &i : issues) {
    if (i.rule == "html-lang")
      found = true;
  }
  CHECK(found);
}

TEST_CASE("html-lang: passes with lang") {
  std::string html =
      "<html lang=\"en\"><head><title>T</title></head><body></body></html>";
  auto issues = checkAccessibility(html, "test.html");
  for (const auto &i : issues) {
    CHECK(i.rule != "html-lang");
  }
}

TEST_CASE("heading-hierarchy: detects skipped level") {
  std::string html =
      "<html lang=\"en\"><head><title>T</title></head>"
      "<body><h1>Title</h1><h3>Skipped</h3></body></html>";
  auto issues = checkAccessibility(html, "test.html");
  bool found = false;
  for (const auto &i : issues) {
    if (i.rule == "heading-hierarchy")
      found = true;
  }
  CHECK(found);
}

TEST_CASE("heading-hierarchy: passes sequential") {
  std::string html =
      "<html lang=\"en\"><head><title>T</title></head>"
      "<body><h1>Title</h1><h2>Sub</h2></body></html>";
  auto issues = checkAccessibility(html, "test.html");
  for (const auto &i : issues) {
    CHECK(i.rule != "heading-hierarchy");
  }
}

TEST_CASE("img-alt: detects missing alt") {
  std::string html =
      "<html lang=\"en\"><head><title>T</title></head>"
      "<body><img src=\"x.png\"></body></html>";
  auto issues = checkAccessibility(html, "test.html");
  bool found = false;
  for (const auto &i : issues) {
    if (i.rule == "img-alt")
      found = true;
  }
  CHECK(found);
}

TEST_CASE("img-alt: passes with alt") {
  std::string html =
      "<html lang=\"en\"><head><title>T</title></head>"
      "<body><img src=\"x.png\" alt=\"desc\"></body></html>";
  auto issues = checkAccessibility(html, "test.html");
  for (const auto &i : issues) {
    CHECK(i.rule != "img-alt");
  }
}

TEST_CASE("empty-link: detects empty link") {
  std::string html =
      "<html lang=\"en\"><head><title>T</title></head>"
      "<body><a href=\"x.html\"></a></body></html>";
  auto issues = checkAccessibility(html, "test.html");
  bool found = false;
  for (const auto &i : issues) {
    if (i.rule == "empty-link")
      found = true;
  }
  CHECK(found);
}

TEST_CASE("empty-link: passes with text") {
  std::string html =
      "<html lang=\"en\"><head><title>T</title></head>"
      "<body><a href=\"x.html\">Click</a></body></html>";
  auto issues = checkAccessibility(html, "test.html");
  for (const auto &i : issues) {
    CHECK(i.rule != "empty-link");
  }
}

TEST_CASE("missing-title: detects missing title") {
  std::string html =
      "<html lang=\"en\"><head></head><body></body></html>";
  auto issues = checkAccessibility(html, "test.html");
  bool found = false;
  for (const auto &i : issues) {
    if (i.rule == "missing-title")
      found = true;
  }
  CHECK(found);
}

TEST_CASE("missing-title: passes with title") {
  std::string html =
      "<html lang=\"en\"><head><title>My Page</title></head>"
      "<body></body></html>";
  auto issues = checkAccessibility(html, "test.html");
  for (const auto &i : issues) {
    CHECK(i.rule != "missing-title");
  }
}

TEST_CASE("viewport-scaling: detects user-scalable=no") {
  std::string html =
      "<html lang=\"en\"><head><title>T</title>"
      "<meta name=\"viewport\" "
      "content=\"width=device-width, user-scalable=no\">"
      "</head><body></body></html>";
  auto issues = checkAccessibility(html, "test.html");
  bool found = false;
  for (const auto &i : issues) {
    if (i.rule == "viewport-scaling")
      found = true;
  }
  CHECK(found);
}

TEST_CASE("viewport-scaling: passes with valid viewport") {
  std::string html =
      "<html lang=\"en\"><head><title>T</title>"
      "<meta name=\"viewport\" "
      "content=\"width=device-width, initial-scale=1.0\">"
      "</head><body></body></html>";
  auto issues = checkAccessibility(html, "test.html");
  for (const auto &i : issues) {
    CHECK(i.rule != "viewport-scaling");
  }
}

TEST_CASE("duplicate-id: detects duplicates") {
  std::string html =
      "<html lang=\"en\"><head><title>T</title></head>"
      "<body><div id=\"x\">A</div><span id=\"x\">B</span>"
      "</body></html>";
  auto issues = checkAccessibility(html, "test.html");
  bool found = false;
  for (const auto &i : issues) {
    if (i.rule == "duplicate-id")
      found = true;
  }
  CHECK(found);
}

TEST_CASE("duplicate-id: passes with unique ids") {
  std::string html =
      "<html lang=\"en\"><head><title>T</title></head>"
      "<body><div id=\"a\">A</div><span id=\"b\">B</span>"
      "</body></html>";
  auto issues = checkAccessibility(html, "test.html");
  for (const auto &i : issues) {
    CHECK(i.rule != "duplicate-id");
  }
}

TEST_CASE("input-label: detects unlabeled input") {
  std::string html =
      "<html lang=\"en\"><head><title>T</title></head>"
      "<body><form><input type=\"text\" name=\"q\"></form>"
      "</body></html>";
  auto issues = checkAccessibility(html, "test.html");
  bool found = false;
  for (const auto &i : issues) {
    if (i.rule == "input-label")
      found = true;
  }
  CHECK(found);
}

TEST_CASE("input-label: passes with ancestor label") {
  std::string html =
      "<html lang=\"en\"><head><title>T</title></head>"
      "<body><form><label>Name<input type=\"text\" "
      "name=\"q\"></label></form></body></html>";
  auto issues = checkAccessibility(html, "test.html");
  for (const auto &i : issues) {
    CHECK(i.rule != "input-label");
  }
}

TEST_CASE("input-label: passes with label for") {
  std::string html =
      "<html lang=\"en\"><head><title>T</title></head>"
      "<body><form><label for=\"inp\">Name</label>"
      "<input type=\"text\" id=\"inp\" name=\"q\">"
      "</form></body></html>";
  auto issues = checkAccessibility(html, "test.html");
  for (const auto &i : issues) {
    CHECK(i.rule != "input-label");
  }
}

TEST_CASE("input-label: skips hidden inputs") {
  std::string html =
      "<html lang=\"en\"><head><title>T</title></head>"
      "<body><form><input type=\"hidden\" name=\"x\">"
      "</form></body></html>";
  auto issues = checkAccessibility(html, "test.html");
  for (const auto &i : issues) {
    CHECK(i.rule != "input-label");
  }
}

TEST_CASE("checkAccessibility returns empty on empty input") {
  auto issues = checkAccessibility("", "test.html");
  CHECK(issues.empty());
}
