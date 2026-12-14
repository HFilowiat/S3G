// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "render/seo.hpp"
#include "config/content.hpp"
#include "core/escape.hpp"
#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace s3g {
namespace detail {
namespace {

struct JsonField {
  std::string key;
  std::string value; // Already JSON encoded.
};

std::string jsonString(std::string_view value) {
  return "\"" + jsonEscape(value) + "\"";
}

std::string jsonObject(const std::vector<JsonField> &fields) {
  std::string out{"{"};
  for (size_t index = 0; index < fields.size(); ++index) {
    if (index > 0) {
      out += ", ";
    }
    out += jsonString(fields[index].key);
    out += ": ";
    out += fields[index].value;
  }
  out += "}";
  return out;
}

void appendTopField(std::string &out, const JsonField &field, bool &first) {
  if (!first) {
    out += ",\n";
  }
  first = false;
  out += "  ";
  out += jsonString(field.key);
  out += ": ";
  out += field.value;
}

std::string websiteObject(const SiteConfig &site) {
  std::vector<JsonField> fields{{"@type", jsonString("WebSite")},
                                {"name", jsonString(site.title)}};
  if (!site.url.empty()) {
    fields.push_back({"url", jsonString(normalizeSiteUrl(site.url))});
  }
  return jsonObject(fields);
}

std::string authorObject(std::string_view name) {
  return jsonObject({{"@type", jsonString("Person")},
                     {"name", jsonString(name)}});
}

std::string publisherObject(const SiteConfig &site) {
  std::vector<JsonField> fields{{"@type", jsonString("Organization")},
                                {"name", jsonString(site.title)}};
  if (!site.url.empty()) {
    fields.push_back({"url", jsonString(normalizeSiteUrl(site.url))});
  }
  if (!site.image.empty()) {
    fields.push_back({"logo", jsonString(site.image)});
  }
  return jsonObject(fields);
}

std::vector<Tag> tagsByName(std::vector<Tag> tags) {
  std::ranges::sort(tags, [](const Tag &left, const Tag &right) {
    if (left.name != right.name) {
      return left.name < right.name;
    }
    return left.slug < right.slug;
  });
  return tags;
}

void appendOpenGraph(std::string &out, std::string_view property,
                     std::string_view content) {
  out += "<meta property=\"";
  out += property;
  out += "\" content=\"";
  escapeHtml(content, out);
  out += "\">\n";
}

std::string openGraphLocale(std::string_view language) {
  std::string locale{language};
  std::ranges::replace(locale, '-', '_');
  return locale;
}

} // namespace

std::string generateJsonLd(const Page &page, const SiteConfig &site) {
  std::vector<JsonField> fields{
      {"@context", jsonString("https://schema.org")}};

  const std::string canonical = absoluteUrl(site.url, page.path);
  switch (page.kind) {
  case PageKind::CollectionEntry: {
    fields.push_back({"@type", jsonString("BlogPosting")});
    fields.push_back({"headline", jsonString(page.title)});
    if (!page.description.empty()) {
      fields.push_back({"description", jsonString(page.description)});
    }
    if (!page.date.empty()) {
      fields.push_back({"datePublished", jsonString(page.date)});
      fields.push_back({"dateModified", jsonString(page.date)});
    }
    const std::string &author =
        page.author.empty() ? site.author : page.author;
    if (!author.empty()) {
      fields.push_back({"author", authorObject(author)});
    }
    fields.push_back({"publisher", publisherObject(site)});
    if (!canonical.empty()) {
      fields.push_back({"url", jsonString(canonical)});
      fields.push_back({"mainEntityOfPage", jsonString(canonical)});
    }
    fields.push_back({"inLanguage", jsonString(site.language)});
    if (!page.tags.empty()) {
      std::string keywords;
      const std::vector<Tag> tags = tagsByName(page.tags);
      for (size_t index = 0; index < tags.size(); ++index) {
        if (index > 0) {
          keywords += ", ";
        }
        keywords += tags[index].name;
      }
      fields.push_back({"keywords", jsonString(keywords)});
    }
    if (!site.image.empty()) {
      fields.push_back({"image", jsonString(site.image)});
    }
    break;
  }
  case PageKind::Standalone:
    fields.push_back({"@type", jsonString("WebPage")});
    fields.push_back({"name", jsonString(page.title)});
    if (!page.description.empty()) {
      fields.push_back({"description", jsonString(page.description)});
    }
    if (!canonical.empty()) {
      fields.push_back({"url", jsonString(canonical)});
    }
    fields.push_back({"inLanguage", jsonString(site.language)});
    break;
  case PageKind::TaxonomyTerm:
  case PageKind::Pagination:
    fields.push_back({"@type", jsonString("CollectionPage")});
    fields.push_back({"name", jsonString(page.title)});
    if (!page.description.empty()) {
      fields.push_back({"description", jsonString(page.description)});
    }
    if (!canonical.empty()) {
      fields.push_back({"url", jsonString(canonical)});
    }
    fields.push_back({"inLanguage", jsonString(site.language)});
    fields.push_back({"isPartOf", websiteObject(site)});
    break;
  }

  std::string json = "<script type=\"application/ld+json\">\n{\n";
  json.reserve(256 + fields.size() * 64);
  bool first = true;
  for (const JsonField &field : fields) {
    appendTopField(json, field, first);
  }
  json += "\n}\n</script>\n";
  return json;
}

std::string generateOpenGraph(const Page &page, const SiteConfig &site) {
  std::string og;
  og.reserve(256 + page.tags.size() * 48);
  appendOpenGraph(og, "og:title", page.title);
  if (!page.description.empty()) {
    appendOpenGraph(og, "og:description", page.description);
  }
  const bool article = page.kind == PageKind::CollectionEntry;
  appendOpenGraph(og, "og:type", article ? "article" : "website");
  const std::string canonical = absoluteUrl(site.url, page.path);
  if (!canonical.empty()) {
    appendOpenGraph(og, "og:url", canonical);
  }
  appendOpenGraph(og, "og:site_name", site.title);
  appendOpenGraph(og, "og:locale", openGraphLocale(site.language));
  if (!site.image.empty()) {
    appendOpenGraph(og, "og:image", site.image);
  }

  if (article) {
    if (!page.date.empty()) {
      appendOpenGraph(og, "article:published_time", page.date);
      appendOpenGraph(og, "article:modified_time", page.date);
    }
    const std::string &author =
        page.author.empty() ? site.author : page.author;
    if (!author.empty()) {
      appendOpenGraph(og, "article:author", author);
    }
    for (const Tag &tag : tagsByName(page.tags)) {
      appendOpenGraph(og, "article:tag", tag.name);
    }
  }
  return og;
}

} // namespace detail
} // namespace s3g
