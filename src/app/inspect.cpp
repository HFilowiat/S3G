// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "app/inspect.hpp"
#include "core/escape.hpp"
#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace s3g {
namespace {

std::string jsonString(std::string_view value) {
  return "\"" + detail::jsonEscape(value) + "\"";
}

std::string joinStrings(const std::vector<std::string> &items,
                        std::string_view separator) {
  std::string out;
  for (size_t index = 0; index < items.size(); ++index) {
    if (index > 0) {
      out += separator;
    }
    out += items[index];
  }
  return out;
}

template <typename Container>
std::string jsonStringArray(const Container &values) {
  std::vector<std::string> encoded;
  encoded.reserve(values.size());
  for (const std::string &value : values) {
    encoded.push_back(jsonString(value));
  }
  return "[" + joinStrings(encoded, ", ") + "]";
}

std::string arrayOfObjects(const std::vector<std::string> &objects) {
  if (objects.empty()) {
    return "[]";
  }
  std::string out{"[\n"};
  for (size_t index = 0; index < objects.size(); ++index) {
    out += "    ";
    out += objects[index];
    out += index + 1 < objects.size() ? ",\n" : "\n";
  }
  out += "  ]";
  return out;
}

void addField(std::vector<std::string> &fields, std::string_view key,
              std::string value) {
  fields.push_back("\"" + std::string{key} + "\": " + std::move(value));
}

std::string jsonObject(const std::vector<std::string> &fields) {
  return "{" + joinStrings(fields, ", ") + "}";
}

std::string tagsJson(const std::vector<Tag> &tags) {
  std::vector<std::string> items;
  items.reserve(tags.size());
  for (const Tag &tag : tags) {
    items.push_back(jsonObject({jsonString("name") + ": " + jsonString(tag.name),
                                jsonString("slug") + ": " + jsonString(tag.slug)}));
  }
  return "[" + joinStrings(items, ", ") + "]";
}

std::string pageObject(const SiteGraph &graph, const Page &page) {
  const PageInputs &inputs = graph.inputs(page);
  std::vector<std::string> fields;
  addField(fields, "path", jsonString(page.path));
  addField(fields, "kind", jsonString(pageKindName(page.kind)));
  addField(fields, "title", jsonString(page.title));
  addField(fields, "layout", jsonString(page.layout));
  addField(fields, "collection", jsonString(page.collection));
  addField(fields, "slug", jsonString(page.slug));
  addField(fields, "date", jsonString(page.date));
  addField(fields, "description", jsonString(page.description));
  addField(fields, "tags", tagsJson(page.tags));
  if (!page.taxonomy.empty()) {
    addField(fields, "taxonomy", jsonString(page.taxonomy));
  }
  if (!page.term.empty()) {
    addField(fields, "term", jsonString(page.term));
  }
  if (!page.termSlug.empty()) {
    addField(fields, "termSlug", jsonString(page.termSlug));
  }
  if (!page.paginationCollection.empty()) {
    addField(fields, "paginationCollection",
             jsonString(page.paginationCollection));
    addField(fields, "pageNumber", std::to_string(page.pageNumber));
    addField(fields, "totalPages", std::to_string(page.totalPages));
  }

  const PostNavigation &navigation = graph.navigation(page);
  addField(fields, "previous",
           navigation.previous == nullptr ? "null"
                                          : jsonString(navigation.previous->path));
  addField(fields, "next",
           navigation.next == nullptr ? "null"
                                      : jsonString(navigation.next->path));

  std::vector<std::string> relatedItems;
  for (const RelatedPage &related : graph.related(page)) {
    relatedItems.push_back(
        jsonObject({jsonString("path") + ": " + jsonString(related.page->path),
                    jsonString("sharedTagCount") + ": " +
                        std::to_string(related.sharedTagCount)}));
  }
  addField(fields, "related", "[" + joinStrings(relatedItems, ", ") + "]");
  addField(fields, "snippets", jsonStringArray(inputs.snippets));
  addField(fields, "prose", jsonStringArray(inputs.prose));
  return jsonObject(fields);
}

std::string collectionObject(const SiteGraph &graph,
                             const Collection &collection) {
  std::vector<std::string> paths;
  for (const Page *page : graph.collectionPages(collection.name)) {
    paths.push_back(page->path);
  }
  return jsonObject(
      {jsonString("name") + ": " + jsonString(collection.name),
       jsonString("pages") + ": " + jsonStringArray(paths)});
}

std::string taxonomyObject(const SiteGraph &graph,
                           const TaxonomyConfig &taxonomy) {
  std::vector<std::string> terms;
  for (const Page *term : graph.pagesByKind(PageKind::TaxonomyTerm)) {
    if (term->taxonomy != taxonomy.name) {
      continue;
    }
    std::vector<std::string> entries;
    for (const Page *entry :
         graph.termEntries(taxonomy.name, term->termSlug)) {
      entries.push_back(entry->path);
    }
    terms.push_back(jsonObject(
        {jsonString("slug") + ": " + jsonString(term->termSlug),
         jsonString("path") + ": " + jsonString(term->path),
         jsonString("entries") + ": " + jsonStringArray(entries)}));
  }
  return jsonObject(
      {jsonString("name") + ": " + jsonString(taxonomy.name),
       jsonString("collections") + ": " + jsonStringArray(taxonomy.collections),
       jsonString("terms") + ": [" + joinStrings(terms, ", ") + "]"});
}

std::string navObject(const NavLink &link) {
  return jsonObject({jsonString("text") + ": " + jsonString(link.text),
                     jsonString("href") + ": " + jsonString(link.href)});
}

void appendSection(std::string &out, std::string_view heading,
                   const std::vector<std::string> &items) {
  if (items.empty()) {
    return;
  }
  out += std::string{heading} + ":\n";
  for (const std::string &item : items) {
    out += "  " + item + "\n";
  }
}

} // namespace

std::string formatGraphJson(const SiteConfig &site, const SiteGraph &graph) {
  std::vector<std::string> pages;
  pages.reserve(site.pages.size());
  for (const Page &page : site.pages) {
    pages.push_back(pageObject(graph, page));
  }

  std::vector<std::string> collections;
  collections.reserve(site.collections.size());
  for (const Collection &collection : site.collections) {
    collections.push_back(collectionObject(graph, collection));
  }

  std::vector<std::string> taxonomies;
  taxonomies.reserve(site.taxonomies.size());
  for (const TaxonomyConfig &taxonomy : site.taxonomies) {
    taxonomies.push_back(taxonomyObject(graph, taxonomy));
  }

  std::vector<std::string> nav;
  nav.reserve(site.nav.size());
  for (const NavLink &link : site.nav) {
    nav.push_back(navObject(link));
  }

  std::vector<std::string> feed;
  for (const Page *page : graph.feedEntries()) {
    feed.push_back(page->path);
  }

  std::vector<std::string> sitemap;
  for (const Page *page : graph.sitemapPages()) {
    sitemap.push_back(page->path);
  }

  const PageInputs &shared = graph.sharedInputs();

  std::string out{"{\n"};
  out += "  \"pages\": " + arrayOfObjects(pages) + ",\n";
  out += "  \"collections\": " + arrayOfObjects(collections) + ",\n";
  out += "  \"taxonomies\": " + arrayOfObjects(taxonomies) + ",\n";
  out += "  \"nav\": " + arrayOfObjects(nav) + ",\n";
  out += "  \"shared\": " + jsonObject({jsonString("snippets") + ": " +
                                           jsonStringArray(shared.snippets),
                                       jsonString("prose") + ": " +
                                           jsonStringArray(shared.prose)}) +
         ",\n";
  out += "  \"feed\": " + jsonStringArray(feed) + ",\n";
  out += "  \"sitemap\": " + jsonStringArray(sitemap) + ",\n";
  out += "  \"outputs\": " + jsonStringArray(graph.outputPaths()) +
         ",\n";
  out += "  \"prose\": " + jsonStringArray(graph.referencedProse()) +
         "\n";
  out += "}\n";
  return out;
}

std::expected<std::string, BuildError>
formatExplain(const SiteGraph &graph, std::string_view pagePath) {
  const Page *page = graph.page(pagePath);
  if (page == nullptr) {
    return std::unexpected(BuildError{"unknown page '" +
                                      std::string{pagePath} + "'"});
  }

  std::string out;
  out += "page: " + page->path + "\n";
  out += "kind: " + std::string{pageKindName(page->kind)} + "\n";
  out += "title: " + page->title + "\n";
  out += "layout: " + page->layout + "\n";

  if (!page->collection.empty()) {
    out += "collection: " + page->collection + "\n";
  }
  if (!page->slug.empty()) {
    out += "slug: " + page->slug + "\n";
  }
  if (!page->date.empty()) {
    out += "date: " + page->date + "\n";
  }
  if (!page->description.empty()) {
    out += "description: " + page->description + "\n";
  }
  if (!page->taxonomy.empty()) {
    out += "taxonomy: " + page->taxonomy + "\n";
  }
  if (!page->term.empty()) {
    out += "term: " + page->term + "\n";
  }
  if (!page->paginationCollection.empty()) {
    out += "pagination: " + page->paginationCollection + " page " +
           std::to_string(page->pageNumber) + " of " +
           std::to_string(page->totalPages) + "\n";
  }

  if (!page->tags.empty()) {
    std::string tags;
    for (size_t index = 0; index < page->tags.size(); ++index) {
      if (index > 0) {
        tags += ", ";
      }
      tags += page->tags[index].name + " (" + page->tags[index].slug + ")";
    }
    out += "tags: " + tags + "\n";
  }

  if (page->kind == PageKind::CollectionEntry) {
    const std::vector<const Page *> &ordered =
        graph.collectionPages(page->collection);
    const auto found = std::ranges::find(ordered, page);
    if (found != ordered.end()) {
      const size_t index = static_cast<size_t>(found - ordered.begin());
      out += "collection position: " + std::to_string(index + 1) + " of " +
             std::to_string(ordered.size()) + "\n";
    }
    const PostNavigation &navigation = graph.navigation(*page);
    out += "previous: " +
           (navigation.previous == nullptr ? std::string{"(none)"}
                                           : navigation.previous->path) +
           "\n";
    out += "next: " +
           (navigation.next == nullptr ? std::string{"(none)"}
                                       : navigation.next->path) +
           "\n";

    std::vector<std::string> related;
    for (const RelatedPage &entry : graph.related(*page)) {
      related.push_back(entry.page->path + " (" +
                        std::to_string(entry.sharedTagCount) + " shared tag" +
                        (entry.sharedTagCount == 1 ? "" : "s") + ")");
    }
    appendSection(out, "related", related);
  }

  if (!page->tags.empty()) {
    std::vector<std::string> terms;
    const TaxonomyConfig *taxonomy =
        graph.taxonomyForCollection(page->collection);
    if (taxonomy != nullptr) {
      for (const Tag &tag : page->tags) {
        const std::string_view path =
            graph.termPath(taxonomy->name, tag.slug);
        terms.push_back(tag.slug + " -> " +
                        (path.empty() ? std::string{"(missing)"}
                                      : std::string{path}));
      }
    }
    appendSection(out, "taxonomy terms", terms);
  }

  const PageInputs &inputs = graph.inputs(*page);
  appendSection(out, "snippets", inputs.snippets);
  appendSection(out, "prose", inputs.prose);

  const PageInputs &shared = graph.sharedInputs();
  appendSection(out, "shared snippets", shared.snippets);
  appendSection(out, "shared prose", shared.prose);

  out += "output: " + page->path + "\n";
  const bool inFeed =
      std::ranges::find(graph.feedEntries(), page) != graph.feedEntries().end();
  const bool inSitemap = std::ranges::find(graph.sitemapPages(), page) !=
                         graph.sitemapPages().end();
  out += "feed entry: " + std::string{inFeed ? "yes" : "no"} + "\n";
  out += "sitemap entry: " + std::string{inSitemap ? "yes" : "no"} + "\n";
  return out;
}

} // namespace s3g
