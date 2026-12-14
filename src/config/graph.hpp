// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "config/site.hpp"
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace s3g {

/// @brief One collection entry's neighbours in sort order.
struct PostNavigation {
  const Page *previous{nullptr};
  const Page *next{nullptr};
};

/// @brief One related-post candidate and its shared tag count.
struct RelatedPage {
  const Page *page{nullptr};
  size_t sharedTagCount{0};
};

/// @brief Snippet and prose inputs referenced by a page or shared slots.
struct PageInputs {
  std::vector<std::string> snippets;
  std::vector<std::string> prose;
};

/// @brief Prepared structural view of an expanded site.
///
/// The graph must be built after all pages, collections, taxonomies and
/// pagination pages have been expanded. It stores pointers into that immutable
/// SiteConfig.
class SiteGraph {
public:
  /// @param site Fully expanded site config.
  explicit SiteGraph(const SiteConfig &site);

  /// @brief Finds a page by output path.
  /// @param path Page output path.
  /// @return The page, or nullptr when absent.
  [[nodiscard]] const Page *page(std::string_view path) const;

  /// @brief Every page output path in normalized form.
  /// @return Page paths.
  [[nodiscard]] const std::set<std::string> &pagePaths() const;

  /// @brief Every generated output path, including feed and sitemap.
  /// @return Normalized output paths.
  [[nodiscard]] const std::set<std::string> &outputPaths() const;

  /// @brief Returns all pages of one kind, in SiteConfig order.
  /// @param kind Page origin.
  /// @return Pointers to matching pages.
  [[nodiscard]] const std::vector<const Page *> &
  pagesByKind(PageKind kind) const;

  /// @brief Number of pages of one kind.
  /// @param kind Page origin.
  /// @return Matching page count.
  [[nodiscard]] size_t count(PageKind kind) const;

  /// @brief Collection entries selected for the Atom feed.
  /// Empty when the feed is disabled. Ordering and feed limit match the
  /// feed contract.
  /// @return Pointers into site.pages in feed order.
  [[nodiscard]] const std::vector<const Page *> &feedEntries() const;

  /// @brief Pages published in the sitemap, sorted by raw output path.
  /// Empty when the sitemap is disabled. Duplicate normalized paths are
  /// collapsed to their first occurrence.
  /// @return Pointers into site.pages in sitemap order.
  [[nodiscard]] const std::vector<const Page *> &sitemapPages() const;

  /// @brief Finds a collection by name.
  /// @param name Collection name.
  /// @return The collection, or nullptr when absent.
  [[nodiscard]] const Collection *collection(std::string_view name) const;

  /// @brief Returns a collection's pages in configured sort order.
  /// @param name Collection name.
  /// @return The ordered page list, or an empty list when absent.
  [[nodiscard]] const std::vector<const Page *> &
  collectionPages(std::string_view name) const;

  /// @brief Finds a taxonomy by name.
  /// @param name Taxonomy name.
  /// @return The taxonomy, or nullptr when absent.
  [[nodiscard]] const TaxonomyConfig *taxonomy(std::string_view name) const;

  /// @brief Finds the first taxonomy whose collection list covers a collection.
  /// @param name Collection name.
  /// @return The matching taxonomy, or nullptr when absent.
  [[nodiscard]] const TaxonomyConfig *
  taxonomyForCollection(std::string_view name) const;

  /// @brief Returns the ordered entries for one taxonomy term.
  /// @param taxonomyName Taxonomy name.
  /// @param termSlug Normalized term slug.
  /// @return Matching entries, or an empty list when absent.
  [[nodiscard]] const std::vector<const Page *> &
  termEntries(std::string_view taxonomyName, std::string_view termSlug) const;

  /// @brief Returns a collection entry's previous and next entries.
  /// @param page Collection entry page.
  /// @return Neighbour pointers, or null pointers for other page kinds.
  [[nodiscard]] const PostNavigation &navigation(const Page &page) const;

  /// @brief Returns a collection entry's ranked related pages.
  /// @param page Collection entry page.
  /// @return At most Collection::related candidates, or an empty list.
  [[nodiscard]] const std::vector<RelatedPage> &related(const Page &page) const;

  /// @brief Returns the output path of one taxonomy term page.
  /// @param taxonomyName Taxonomy name.
  /// @param termSlug Normalized term slug.
  /// @return The expanded page path, or an empty view when absent.
  [[nodiscard]] std::string_view
  termPath(std::string_view taxonomyName, std::string_view termSlug) const;

  /// @brief Every prose file referenced by the config.
  /// @return Normalized relative prose paths.
  [[nodiscard]] const std::set<std::string> &referencedProse() const;

  /// @brief Snippet and prose inputs referenced by one page.
  /// @param page Page to inspect.
  /// @return Sorted input lists, or an empty value for unknown pages.
  [[nodiscard]] const PageInputs &inputs(const Page &page) const;

  /// @brief Snippet and prose inputs referenced by site-wide slots.
  /// @return Sorted input lists.
  [[nodiscard]] const PageInputs &sharedInputs() const;

private:
  std::map<std::string, const Page *, std::less<>> pages_;
  std::set<std::string> pagePaths_;
  std::set<std::string> outputPaths_;
  std::map<PageKind, std::vector<const Page *>> pagesByKind_;
  std::vector<const Page *> feedEntries_;
  std::vector<const Page *> sitemapPages_;
  std::map<std::string, const Collection *, std::less<>> collections_;
  std::map<std::string, std::vector<const Page *>, std::less<>>
      collectionPages_;
  std::map<std::string, const TaxonomyConfig *, std::less<>> taxonomies_;
  std::map<std::string, const TaxonomyConfig *, std::less<>>
      taxonomyByCollection_;
  std::map<std::string,
           std::map<std::string, std::vector<const Page *>, std::less<>>,
           std::less<>>
      termEntries_;
  std::map<const Page *, PostNavigation> navigation_;
  std::map<const Page *, std::vector<RelatedPage>> related_;
  std::map<std::string, std::map<std::string, std::string, std::less<>>,
           std::less<>>
      termPaths_;
  std::set<std::string> referencedProse_;
  std::map<const Page *, PageInputs> pageInputs_;
  PageInputs sharedInputs_;
};

} // namespace s3g
