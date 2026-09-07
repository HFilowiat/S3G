// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "html_checker.hpp"
#include <doctest/doctest.h>
#include <string>

using namespace s3g;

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

TEST_CASE("img-alt reports rendered-output coordinates") {
  std::string html =
      "<html lang=\"en\">\n<head><title>T</title></head>\n"
      "<body>\n<img src=\"x.png\">\n<img src=\"y.png\" alt=\"ok\">\n"
      "<img src=\"z.png\">\n</body></html>";

  auto issues = checkAccessibility(html, "test.html");

  std::vector<std::pair<size_t, size_t>> locations;
  for (const auto &issue : issues) {
    REQUIRE(issue.rule == "img-alt");
    locations.emplace_back(issue.line, issue.column);
  }

  REQUIRE(locations.size() == 2);
  CHECK(locations[0] == std::make_pair(size_t{4}, size_t{1}));
  CHECK(locations[1] == std::make_pair(size_t{6}, size_t{1}));
  CHECK(issues[0].message.find("(rendered output)") != std::string::npos);
}

TEST_CASE("self-closing tags are indexed like plain start tags") {
  std::string html =
      "<html lang=\"en\">\n<head><title>T</title></head>\n<body>\n"
      "<img src=\"x.png\"/>\n</body></html>";

  auto issues = checkAccessibility(html, "test.html");

  REQUIRE(issues.size() == 1);
  CHECK(issues[0].rule == "img-alt");
  CHECK(issues[0].line == 4);
}

TEST_CASE("heading-hierarchy points at the offending heading") {
  std::string html =
      "<html lang=\"en\">\n<head><title>T</title></head>\n<body>\n"
      "<h1>Title</h1>\n<h3>Skipped</h3>\n</body></html>";

  auto issues = checkAccessibility(html, "test.html");

  REQUIRE(issues.size() == 1);
  CHECK(issues[0].rule == "heading-hierarchy");
  CHECK(issues[0].line == 5);
}

TEST_CASE("duplicate-id points at the repeated element") {
  std::string html =
      "<html lang=\"en\">\n<head><title>T</title></head>\n<body>\n"
      "<div id=\"x\">A</div>\n<span id=\"x\">B</span>\n</body></html>";

  auto issues = checkAccessibility(html, "test.html");

  bool found = false;
  for (const auto &issue : issues) {
    if (issue.rule == "duplicate-id") {
      found = true;
      CHECK(issue.line == 5);
      CHECK(issue.message.find("'x' (rendered output)") != std::string::npos);
      CHECK(issue.message.find("'(rendered output)") == std::string::npos);
    }
  }
  CHECK(found);
}

TEST_CASE("viewport-scaling points at the offending meta") {
  std::string html =
      "<html lang=\"en\">\n<head><title>T</title>\n"
      "<meta name=\"viewport\" "
      "content=\"width=device-width, user-scalable=no\">\n"
      "</head><body></body></html>";

  auto issues = checkAccessibility(html, "test.html");

  bool found = false;
  for (const auto &issue : issues) {
    if (issue.rule == "viewport-scaling") {
      found = true;
      CHECK(issue.line == 3);
      CHECK(issue.message.find("(rendered output)") != std::string::npos);
    }
  }
  CHECK(found);
}

TEST_CASE("input-label points at the unlabeled input") {
  std::string html =
      "<html lang=\"en\">\n<head><title>T</title></head>\n<body>\n"
      "<form>\n<input type=\"text\" name=\"q\">\n</form>\n"
      "</body></html>";

  auto issues = checkAccessibility(html, "test.html");

  bool found = false;
  for (const auto &issue : issues) {
    if (issue.rule == "input-label") {
      found = true;
      CHECK(issue.line == 5);
    }
  }
  CHECK(found);
}

TEST_CASE("absence checks anchor at file level without suffix") {
  std::string html = "<html><head></head><body></body></html>";

  auto issues = checkAccessibility(html, "test.html");

  bool sawLang = false;
  bool sawTitle = false;
  for (const auto &issue : issues) {
    if (issue.rule == "html-lang") {
      sawLang = true;
      CHECK(issue.line == 1);
      CHECK(issue.column == 1);
      CHECK(issue.message.find("(rendered output)") == std::string::npos);
    }
    if (issue.rule == "missing-title") {
      sawTitle = true;
    }
  }
  CHECK(sawLang);
  CHECK(sawTitle);
}
