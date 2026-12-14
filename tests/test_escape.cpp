// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "core/escape.hpp"
#include <doctest/doctest.h>
#include <string>

using namespace s3g;

namespace {

TEST_CASE("escapeHtml empty string stays empty") {
  CHECK(detail::escapeHtml("").empty());
}

TEST_CASE("escapeHtml leaves plain text untouched") {
  const std::string plain = "Hello, world! 123";
  CHECK(detail::escapeHtml(plain) == plain);
}

TEST_CASE("escapeHtml escapes every special character") {
  CHECK(detail::escapeHtml("&") == "&amp;");
  CHECK(detail::escapeHtml("<") == "&lt;");
  CHECK(detail::escapeHtml(">") == "&gt;");
  CHECK(detail::escapeHtml("\"") == "&quot;");
  CHECK(detail::escapeHtml("'") == "&#39;");
}

TEST_CASE("escapeHtml escapes special characters in sequence") {
  const std::string raw = "<a href=\"x\" title='y'>&</a>";
  const std::string escaped =
      "&lt;a href=&quot;x&quot; title=&#39;y&#39;&gt;&amp;&lt;/a&gt;";
  CHECK(detail::escapeHtml(raw) == escaped);
}

TEST_CASE("escapeHtml append overload appends to existing output") {
  std::string out = "prefix";
  detail::escapeHtml("&<>\"'", out);
  CHECK(out == "prefix&amp;&lt;&gt;&quot;&#39;");
}

TEST_CASE("escapeHtml return overload matches append overload") {
  const std::string in = "a & b < c > d \" e ' f";
  std::string append;
  detail::escapeHtml(in, append);
  CHECK(detail::escapeHtml(in) == append);
}

TEST_CASE("jsonEscape empty string stays empty") {
  CHECK(detail::jsonEscape("").empty());
}

TEST_CASE("jsonEscape escapes quote and backslash") {
  CHECK(detail::jsonEscape("\"") == "\\\"");
  CHECK(detail::jsonEscape("\\") == "\\\\");
  CHECK(detail::jsonEscape("a\"b\\c") == "a\\\"b\\\\c");
}

TEST_CASE("jsonEscape escapes whitespace escapes") {
  CHECK(detail::jsonEscape("\n") == "\\n");
  CHECK(detail::jsonEscape("\r") == "\\r");
  CHECK(detail::jsonEscape("\t") == "\\t");
}

TEST_CASE("jsonEscape escapes script-terminating characters") {
  CHECK(detail::jsonEscape("<") == "\\u003c");
  CHECK(detail::jsonEscape(">") == "\\u003e");
  CHECK(detail::jsonEscape("&") == "\\u0026");
}

TEST_CASE("jsonEscape escapes a closing script tag") {
  const auto escaped = detail::jsonEscape("</script><script>");
  CHECK(escaped.find("<") == std::string::npos);
  CHECK(escaped.find(">") == std::string::npos);
  CHECK(escaped.find("</script>") == std::string::npos);
  CHECK(escaped.find("\\u003c/script\\u003e") != std::string::npos);
}

TEST_CASE("jsonEscape escapes control characters below 0x20 as hex") {
  CHECK(detail::jsonEscape(std::string("\x01", 1)) == "\\u0001");
  CHECK(detail::jsonEscape(std::string("\x00", 1)) == "\\u0000");
  CHECK(detail::jsonEscape(std::string("\x1f", 1)) == "\\u001f");
  CHECK(detail::jsonEscape("a\x06"
                           "b") == "a\\u0006b");
}

TEST_CASE("jsonEscape keeps printable characters and utf-8 bytes") {
  CHECK(detail::jsonEscape("plain text 123") == "plain text 123");
  CHECK(detail::jsonEscape("żółć") == "żółć");
  CHECK(detail::jsonEscape("😀") == "😀");
  CHECK(detail::jsonEscape(std::string("\x7f", 1)) == std::string("\x7f", 1));
}

} // namespace
