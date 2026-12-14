// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "output/feed.hpp"
#include "config/content.hpp"
#include "config/graph.hpp"
#include "core/filesystem.hpp"
#include <algorithm>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace s3g {
namespace {

// Stable order: slug, then display name.
std::vector<Tag> tagsBySlug(std::vector<Tag> tags) {
  std::ranges::sort(tags, [](const Tag &left, const Tag &right) {
    if (left.slug != right.slug) {
      return left.slug < right.slug;
    }
    return left.name < right.name;
  });
  return tags;
}

const std::string &entrySummary(const Page &page) {
  return page.summary.empty() ? page.description : page.summary;
}

void appendElement(std::string &out, std::string_view indent,
                   std::string_view name, std::string_view value) {
  out += indent;
  out += '<';
  out += name;
  out += '>';
  out += xmlEscape(value);
  out += "</";
  out += name;
  out += ">\n";
}

} // namespace

bool hasInvalidXmlControl(std::string_view text) {
  for (const char raw : text) {
    const unsigned char character = static_cast<unsigned char>(raw);
    if (character < 0x20 && character != '\t' && character != '\n' &&
        character != '\r') {
      return true;
    }
  }
  return false;
}

std::string xmlEscape(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (const char raw : text) {
    const unsigned char character = static_cast<unsigned char>(raw);
    switch (character) {
    case '&':
      out += "&amp;";
      break;
    case '<':
      out += "&lt;";
      break;
    case '>':
      out += "&gt;";
      break;
    case '"':
      out += "&quot;";
      break;
    case '\'':
      out += "&apos;";
      break;
    default:
      if (character < 0x20 && character != '\t' && character != '\n' &&
          character != '\r') {
        out += "\xEF\xBF\xBD"; // U+FFFD replacement character.
      } else {
        out += raw;
      }
      break;
    }
  }
  return out;
}

std::string atomTimestamp(std::string_view date) {
  if (!isValidIsoDate(date)) {
    return std::string{date};
  }
  return std::string{date} + "T00:00:00Z";
}

namespace {

std::expected<std::string, BuildError>
generateAtomFeedImpl(const SiteConfig &site, const FeedConfig &feed,
                     const std::vector<const Page *> &entries) {
  if (entries.empty()) {
    return std::unexpected(
        BuildError{"feed requires at least one collection entry"});
  }

  const std::string feedUrl = absoluteUrl(site.url, feed.path);
  const std::string siteRoot = normalizeSiteUrl(site.url) + "/";
  const std::string updated = atomTimestamp(entries.front()->date);

  std::string xml = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n";
  xml.reserve(512 + entries.size() * 512);
  xml += "<feed xmlns=\"http://www.w3.org/2005/Atom\">\n";
  appendElement(xml, "  ", "id", feedUrl);
  appendElement(xml, "  ", "title", site.title);
  if (!site.description.empty()) {
    appendElement(xml, "  ", "subtitle", site.description);
  }
  appendElement(xml, "  ", "updated", updated);
  xml += "  <author><name>" + xmlEscape(site.author) + "</name></author>\n";
  xml += "  <link rel=\"self\" href=\"" + xmlEscape(feedUrl) + "\"/>\n";
  xml += "  <link rel=\"alternate\" href=\"" + xmlEscape(siteRoot) + "\"/>\n";

  for (const Page *entry : entries) {
    const std::string entryUrl = absoluteUrl(site.url, entry->path);
    const std::string timestamp = atomTimestamp(entry->date);
    const std::string &author =
        entry->author.empty() ? site.author : entry->author;
    xml += "  <entry>\n";
    appendElement(xml, "    ", "id", entryUrl);
    appendElement(xml, "    ", "title", entry->title);
    xml += "    <link rel=\"alternate\" href=\"" + xmlEscape(entryUrl) +
           "\"/>\n";
    appendElement(xml, "    ", "published", timestamp);
    appendElement(xml, "    ", "updated", timestamp);
    xml += "    <summary type=\"text\">";
    xml += xmlEscape(entrySummary(*entry));
    xml += "</summary>\n";
    xml += "    <author><name>" + xmlEscape(author) + "</name></author>\n";
    for (const Tag &tag : tagsBySlug(entry->tags)) {
      xml += "    <category term=\"" + xmlEscape(tag.slug) + "\"/>\n";
    }
    xml += "  </entry>\n";
  }

  xml += "</feed>\n";
  return xml;
}

} // namespace

std::expected<std::string, BuildError>
generateAtomFeed(const SiteConfig &site, const SiteGraph &graph) {
  if (!site.feed) {
    return std::unexpected(BuildError{"Atom feed is not enabled"});
  }
  const std::expected<void, BuildError> url =
      validateAbsoluteHttpUrl(site.url, "url", true);
  if (!url) {
    return std::unexpected(url.error());
  }
  if (site.author.empty()) {
    return std::unexpected(
        BuildError{"feed requires a non-empty site author"});
  }
  return generateAtomFeedImpl(site, *site.feed, graph.feedEntries());
}

namespace {

std::string generateSitemapImpl(const SiteConfig &site,
                                const std::vector<const Page *> &pages) {
  std::string xml = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n";
  xml.reserve(256 + pages.size() * 128);
  xml += "<urlset xmlns=\"http://www.sitemaps.org/schemas/sitemap/0.9\">\n";
  for (const Page *page : pages) {
    xml += "  <url>\n";
    appendElement(xml, "    ", "loc", absoluteUrl(site.url, page->path));
    if (!page->date.empty()) {
      appendElement(xml, "    ", "lastmod", page->date);
    }
    xml += "  </url>\n";
  }
  xml += "</urlset>\n";
  return xml;
}

} // namespace

std::expected<std::string, BuildError>
generateSitemap(const SiteConfig &site, const SiteGraph &graph) {
  if (!site.sitemap) {
    return std::unexpected(BuildError{"sitemap is not enabled"});
  }
  const std::expected<void, BuildError> url =
      validateAbsoluteHttpUrl(site.url, "url", true);
  if (!url) {
    return std::unexpected(url.error());
  }
  return generateSitemapImpl(site, graph.sitemapPages());
}

namespace {

std::vector<std::string>
validateWebOutputsImpl(const SiteConfig &site,
                       const std::set<std::string> &pagePaths,
                       const std::vector<const Page *> &feedEntries) {
  std::vector<std::string> warnings;

  if (site.feed) {
    const std::expected<void, BuildError> url =
        validateAbsoluteHttpUrl(site.url, "url", true);
    if (!url) {
      warnings.push_back("feed: " + url.error().formatted());
    }
    if (site.author.empty()) {
      warnings.push_back("feed: site author must not be empty");
    }
    const std::expected<void, BuildError> path =
        validateXmlOutputPath(site.feed->path, "feed path");
    if (!path) {
      warnings.push_back("feed: " + path.error().formatted());
    }
    if (pagePaths.contains(comparisonPath(site.feed->path))) {
      warnings.push_back("feed: path '" + site.feed->path +
                         "' collides with a page path");
    }
    if (hasInvalidXmlControl(site.title) ||
        hasInvalidXmlControl(site.description) ||
        hasInvalidXmlControl(site.author)) {
      warnings.push_back("feed: site metadata contains an invalid XML control "
                         "character");
    }

    const std::vector<const Page *> &entries = feedEntries;
    if (entries.empty()) {
      warnings.push_back("feed: no collection entries are selected");
    }
    std::set<std::string> ids;
    for (const Page *entry : entries) {
      const std::string label = "feed: entry '" +
                                (entry->slug.empty() ? entry->path
                                                     : entry->slug) +
                                "' ";
      if (entry->title.empty()) {
        warnings.push_back(label + "has no title");
      }
      if (entry->date.empty() || !isValidIsoDate(entry->date)) {
        warnings.push_back(label + "has no valid date");
      }
      if (entrySummary(*entry).empty()) {
        warnings.push_back(label + "has no summary");
      }
      if (hasInvalidXmlControl(entry->title) ||
          hasInvalidXmlControl(entrySummary(*entry)) ||
          hasInvalidXmlControl(entry->author)) {
        warnings.push_back(label +
                           "contains an invalid XML control character");
      }
      const std::string id = absoluteUrl(site.url, entry->path);
      if (!ids.insert(id.empty() ? entry->path : id).second) {
        warnings.push_back(label + "duplicates another feed entry id");
      }
    }
  }

  if (site.sitemap) {
    const std::expected<void, BuildError> url =
        validateAbsoluteHttpUrl(site.url, "url", true);
    if (!url) {
      warnings.push_back("sitemap: " + url.error().formatted());
    }
    const std::expected<void, BuildError> path =
        validateXmlOutputPath(site.sitemap->path, "sitemap path");
    if (!path) {
      warnings.push_back("sitemap: " + path.error().formatted());
    }
    if (pagePaths.contains(comparisonPath(site.sitemap->path))) {
      warnings.push_back("sitemap: path '" + site.sitemap->path +
                         "' collides with a page path");
    }
  }

  if (site.feed && site.sitemap &&
      comparisonPath(site.feed->path) == comparisonPath(site.sitemap->path)) {
    warnings.push_back("feed path and sitemap path must differ");
  }

  return warnings;
}

} // namespace

std::vector<std::string>
validateWebOutputs(const SiteConfig &site, const SiteGraph &graph) {
  return validateWebOutputsImpl(site, graph.pagePaths(), graph.feedEntries());
}

} // namespace s3g
