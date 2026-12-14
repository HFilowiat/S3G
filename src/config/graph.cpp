// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "config/graph.hpp"
#include "config/content.hpp"
#include "core/filesystem.hpp"
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace s3g {
namespace {

void collectElementInputs(const Element &element,
                          std::set<std::string> &snippets,
                          std::set<std::string> &prose) {
  visitElementTree(element, [&](const Element &current) {
    if (!current.snippet.empty()) {
      snippets.insert(current.snippet);
    }
    if (current.from) {
      prose.insert(comparisonPath(*current.from));
    }
  });
}

void sortTermEntries(std::vector<const Page *> &entries) {
  std::ranges::sort(entries, [](const Page *left, const Page *right) {
    if (left->date != right->date) {
      return left->date > right->date;
    }
    if (left->collection != right->collection) {
      return left->collection < right->collection;
    }
    if (left->slug != right->slug) {
      return left->slug < right->slug;
    }
    return left->path < right->path;
  });
}

std::vector<RelatedPage>
relatedFor(const Page &page, const std::vector<const Page *> &orderedPages,
           size_t limit) {
  std::vector<RelatedPage> related;
  if (limit == 0) {
    return related;
  }

  std::set<std::string> ownTags;
  for (const Tag &tag : page.tags) {
    ownTags.insert(tag.slug);
  }

  for (const Page *candidate : orderedPages) {
    if (candidate == &page || candidate->path == page.path) {
      continue;
    }
    size_t shared = 0;
    for (const Tag &tag : candidate->tags) {
      if (ownTags.contains(tag.slug)) {
        ++shared;
      }
    }
    if (shared > 0) {
      related.push_back(RelatedPage{.page = candidate, .sharedTagCount = shared});
    }
  }

  std::ranges::sort(related, [](const RelatedPage &left,
                                const RelatedPage &right) {
    if (left.sharedTagCount != right.sharedTagCount) {
      return left.sharedTagCount > right.sharedTagCount;
    }
    if (left.page->date != right.page->date) {
      return left.page->date > right.page->date;
    }
    if (left.page->slug != right.page->slug) {
      return left.page->slug < right.page->slug;
    }
    return left.page->path < right.page->path;
  });
  if (related.size() > limit) {
    related.resize(limit);
  }
  return related;
}

bool feedCollectionSelected(const FeedConfig &feed,
                            std::string_view collection) {
  if (feed.collections.empty()) {
    return true;
  }
  return std::ranges::find(feed.collections, collection) !=
         feed.collections.end();
}

} // namespace

SiteGraph::SiteGraph(const SiteConfig &site) {
  for (const Page &page : site.pages) {
    const std::string path = comparisonPath(page.path);
    pages_.emplace(path, &page);
    pagePaths_.insert(path);
    pagesByKind_[page.kind].push_back(&page);
  }
  outputPaths_ = pagePaths_;
  if (site.feed) {
    outputPaths_.insert(comparisonPath(site.feed->path));
    for (const Page *page : pagesByKind_[PageKind::CollectionEntry]) {
      if (feedCollectionSelected(*site.feed, page->collection)) {
        feedEntries_.push_back(page);
      }
    }
    std::ranges::sort(feedEntries_, [](const Page *left, const Page *right) {
      if (left->date != right->date) {
        return left->date > right->date;
      }
      if (left->slug != right->slug) {
        return left->slug < right->slug;
      }
      return left->path < right->path;
    });
    if (site.feed->limit != 0 && feedEntries_.size() > site.feed->limit) {
      feedEntries_.resize(site.feed->limit);
    }
  }
  if (site.sitemap) {
    outputPaths_.insert(comparisonPath(site.sitemap->path));
    sitemapPages_.reserve(site.pages.size());
    for (const Page &page : site.pages) {
      if (!page.path.empty()) {
        sitemapPages_.push_back(&page);
      }
    }
    std::ranges::sort(sitemapPages_, [](const Page *left, const Page *right) {
      return left->path < right->path;
    });
    std::set<std::string> seen;
    std::erase_if(sitemapPages_, [&seen](const Page *page) {
      return !seen.insert(comparisonPath(page->path)).second;
    });
  }

  for (const Collection &collection : site.collections) {
    collections_.emplace(collection.name, &collection);
    collectionPages_.emplace(collection.name,
                             sortedCollectionPages(site, collection));
  }

  for (const Collection &collection : site.collections) {
    const std::vector<const Page *> &pages =
        collectionPages_.at(collection.name);
    for (size_t index = 0; index < pages.size(); ++index) {
      PostNavigation navigation;
      if (index > 0) {
        navigation.previous = pages[index - 1];
      }
      if (index + 1 < pages.size()) {
        navigation.next = pages[index + 1];
      }
      navigation_.emplace(pages[index], navigation);
    }
    if (collection.related > 0) {
      for (const Page *page : pages) {
        related_.emplace(
            page, relatedFor(*page, pages, collection.related));
      }
    }
  }

  for (const TaxonomyConfig &taxonomy : site.taxonomies) {
    taxonomies_.emplace(taxonomy.name, &taxonomy);
    for (const std::string &collection : taxonomy.collections) {
      taxonomyByCollection_.try_emplace(collection, &taxonomy);
    }

    std::map<std::string, std::vector<const Page *>, std::less<>> &byTerm =
        termEntries_[taxonomy.name];
    std::map<std::string, std::set<const Page *>, std::less<>> seenByTerm;
    for (const std::string &collectionName : taxonomy.collections) {
      const auto collection = collectionPages_.find(collectionName);
      if (collection == collectionPages_.end()) {
        continue;
      }
      for (const Page *page : collection->second) {
        for (const Tag &tag : page->tags) {
          if (seenByTerm[tag.slug].insert(page).second) {
            byTerm[tag.slug].push_back(page);
          }
        }
      }
    }
    if (taxonomy.collections.size() > 1) {
      for (auto &[term, entries] : byTerm) {
        static_cast<void>(term);
        sortTermEntries(entries);
      }
    }
  }

  for (const Page &page : site.pages) {
    if (page.kind == PageKind::TaxonomyTerm) {
      if (!page.taxonomy.empty() && !page.termSlug.empty()) {
        termPaths_[page.taxonomy][page.termSlug] = page.path;
      }
      continue;
    }
    for (const Tag &tag : page.tags) {
      const TaxonomyConfig *taxonomy =
          taxonomyForCollection(page.collection);
      if (taxonomy == nullptr) {
        continue;
      }
      const std::expected<std::string, BuildError> path =
          expandTaxonomyPermalink(*taxonomy, tag.slug);
      if (path) {
        termPaths_[taxonomy->name].try_emplace(tag.slug, *path);
      }
    }
  }

  {
    std::set<std::string> snippets;
    std::set<std::string> prose;
    for (const auto &[slotName, elements] : site.slots) {
      static_cast<void>(slotName);
      for (const Element &element : elements) {
        collectElementInputs(element, snippets, prose);
      }
    }
    sharedInputs_.snippets.assign(snippets.begin(), snippets.end());
    sharedInputs_.prose.assign(prose.begin(), prose.end());
    referencedProse_.insert(prose.begin(), prose.end());
  }

  for (const Page &page : site.pages) {
    std::set<std::string> snippets;
    std::set<std::string> prose;
    if (!page.layout.empty()) {
      snippets.insert(page.layout);
    }
    for (const Element &element : page.elements) {
      collectElementInputs(element, snippets, prose);
    }
    for (const auto &[slotName, elements] : page.slots) {
      static_cast<void>(slotName);
      for (const Element &element : elements) {
        collectElementInputs(element, snippets, prose);
      }
    }
    PageInputs inputs;
    inputs.snippets.assign(snippets.begin(), snippets.end());
    inputs.prose.assign(prose.begin(), prose.end());
    referencedProse_.insert(prose.begin(), prose.end());
    pageInputs_.emplace(&page, std::move(inputs));
  }

  for (const Collection &collection : site.collections) {
    for (const CollectionEntry &entry : collection.entries) {
      if (entry.from) {
        referencedProse_.insert(comparisonPath(*entry.from));
      }
      std::set<std::string> ignoredSnippets;
      std::set<std::string> prose;
      for (const Element &element : entry.elements) {
        collectElementInputs(element, ignoredSnippets, prose);
      }
      referencedProse_.insert(prose.begin(), prose.end());
    }
  }
}

const Page *SiteGraph::page(std::string_view path) const {
  const auto found = pages_.find(comparisonPath(path));
  return found == pages_.end() ? nullptr : found->second;
}

const std::set<std::string> &SiteGraph::pagePaths() const { return pagePaths_; }

const std::set<std::string> &SiteGraph::outputPaths() const {
  return outputPaths_;
}

const std::vector<const Page *> &SiteGraph::pagesByKind(PageKind kind) const {
  static const std::vector<const Page *> empty;
  const auto found = pagesByKind_.find(kind);
  return found == pagesByKind_.end() ? empty : found->second;
}

size_t SiteGraph::count(PageKind kind) const { return pagesByKind(kind).size(); }

const std::vector<const Page *> &SiteGraph::feedEntries() const {
  return feedEntries_;
}

const std::vector<const Page *> &SiteGraph::sitemapPages() const {
  return sitemapPages_;
}

const Collection *SiteGraph::collection(std::string_view name) const {
  const auto found = collections_.find(name);
  return found == collections_.end() ? nullptr : found->second;
}

const std::vector<const Page *> &
SiteGraph::collectionPages(std::string_view name) const {
  static const std::vector<const Page *> empty;
  const auto found = collectionPages_.find(name);
  return found == collectionPages_.end() ? empty : found->second;
}

const TaxonomyConfig *SiteGraph::taxonomy(std::string_view name) const {
  const auto found = taxonomies_.find(name);
  return found == taxonomies_.end() ? nullptr : found->second;
}

const TaxonomyConfig *
SiteGraph::taxonomyForCollection(std::string_view name) const {
  const auto found = taxonomyByCollection_.find(name);
  return found == taxonomyByCollection_.end() ? nullptr : found->second;
}

const std::vector<const Page *> &
SiteGraph::termEntries(std::string_view taxonomyName,
                       std::string_view termSlug) const {
  static const std::vector<const Page *> empty;
  const auto taxonomy = termEntries_.find(taxonomyName);
  if (taxonomy == termEntries_.end()) {
    return empty;
  }
  const auto term = taxonomy->second.find(termSlug);
  return term == taxonomy->second.end() ? empty : term->second;
}

const PostNavigation &SiteGraph::navigation(const Page &page) const {
  static const PostNavigation empty;
  const auto found = navigation_.find(&page);
  return found == navigation_.end() ? empty : found->second;
}

const std::vector<RelatedPage> &SiteGraph::related(const Page &page) const {
  static const std::vector<RelatedPage> empty;
  const auto found = related_.find(&page);
  return found == related_.end() ? empty : found->second;
}

std::string_view SiteGraph::termPath(std::string_view taxonomyName,
                                     std::string_view termSlug) const {
  const auto taxonomy = termPaths_.find(taxonomyName);
  if (taxonomy == termPaths_.end()) {
    return {};
  }
  const auto term = taxonomy->second.find(termSlug);
  return term == taxonomy->second.end() ? std::string_view{}
                                        : std::string_view{term->second};
}

const std::set<std::string> &SiteGraph::referencedProse() const {
  return referencedProse_;
}

const PageInputs &SiteGraph::inputs(const Page &page) const {
  static const PageInputs empty;
  const auto found = pageInputs_.find(&page);
  return found == pageInputs_.end() ? empty : found->second;
}

const PageInputs &SiteGraph::sharedInputs() const { return sharedInputs_; }

} // namespace s3g
