// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "seo.hpp"
#include "escape.hpp"
#include <string>

namespace s3g {
namespace detail {

std::string generateJsonLd(const Page &page, const SiteConfig &site) {
  std::string json = "<script type=\"application/ld+json\">\n";
  json += "{\n";
  json += "  \"@type\": \"WebPage\",\n";
  json += "  \"name\": \"" + jsonEscape(page.title) + "\"";
  if (!page.description.empty()) {
    json += ",\n  \"description\": \"" + jsonEscape(page.description) + "\"";
  }
  if (!site.url.empty()) {
    json += ",\n  \"url\": \"" + jsonEscape(site.url + "/" + page.path) + "\"";
  }
  if (!page.date.empty()) {
    json += ",\n  \"dateModified\": \"" + jsonEscape(page.date) + "\"";
  }
  json += "\n}\n";
  json += "</script>\n";
  return json;
}

std::string generateOpenGraph(const Page &page) {
  std::string og;
  og += "<meta property=\"og:title\" content=\"" + escapeHtml(page.title) +
        "\">\n";
  if (!page.description.empty()) {
    og += "<meta property=\"og:description\" content=\"" +
          escapeHtml(page.description) + "\">\n";
  }
  og += "<meta property=\"og:type\" content=\"website\">\n";
  return og;
}

} // namespace detail
} // namespace s3g
