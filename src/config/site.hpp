// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace s3g {

/// @brief Slot names the generator fills itself; user configs may not use
/// them. Kept in one place so yaml validation and the soundness pass agree.
inline constexpr std::string_view reservedBodySlot = "body";
inline constexpr std::array<std::string_view, 1> reservedSlots{
    reservedBodySlot};

/// @brief Value names the generator injects into every page frame. Shared by
/// the renderer (injection) and the soundness pass (what counts as provided)
/// so auditing can't drift from injection.
inline constexpr std::string_view injectedSiteName = "siteName";
inline constexpr std::string_view injectedTitle = "title";
inline constexpr std::string_view injectedDate = "date";
inline constexpr std::string_view injectedDescription = "description";
inline constexpr std::string_view injectedJsonLd = "jsonLd";
inline constexpr std::string_view injectedOpenGraph = "openGraph";
inline constexpr std::string_view injectedLanguage = "language";
inline constexpr std::string_view injectedSiteUrl = "siteUrl";
inline constexpr std::string_view injectedRootPrefix = "rootPrefix";
inline constexpr std::string_view injectedCanonicalUrl = "canonicalUrl";
inline constexpr std::string_view injectedSlug = "slug";
inline constexpr std::string_view injectedCollection = "collection";
inline constexpr std::string_view injectedSummary = "summary";
inline constexpr std::string_view injectedAuthor = "author";
inline constexpr std::string_view injectedDateIso = "dateIso";
inline constexpr std::string_view injectedDateDisplay = "dateDisplay";
inline constexpr std::string_view injectedPageKind = "pageKind";
inline constexpr std::string_view injectedTaxonomy = "taxonomy";
inline constexpr std::string_view injectedTerm = "term";
inline constexpr std::string_view injectedTermSlug = "termSlug";
inline constexpr std::string_view injectedTermUrl = "termUrl";
inline constexpr std::string_view injectedPageNumber = "pageNumber";
inline constexpr std::string_view injectedTotalPages = "totalPages";
inline constexpr std::string_view injectedPrevPageUrl = "prevPageUrl";
inline constexpr std::string_view injectedNextPageUrl = "nextPageUrl";
inline constexpr std::string_view injectedFirstPageUrl = "firstPageUrl";
inline constexpr std::string_view injectedLastPageUrl = "lastPageUrl";
inline constexpr std::string_view injectedPrevPostUrl = "prevPostUrl";
inline constexpr std::string_view injectedPrevPostTitle = "prevPostTitle";
inline constexpr std::string_view injectedNextPostUrl = "nextPostUrl";
inline constexpr std::string_view injectedNextPostTitle = "nextPostTitle";
inline constexpr std::string_view injectedSharedTagCount = "sharedTagCount";

/// @brief Every value name the generator can inject, in one canonical list.
inline constexpr std::array<std::string_view, 32> injectedValueNames{
    injectedSiteName,       injectedTitle,          injectedDate,
    injectedDescription,    injectedJsonLd,         injectedOpenGraph,
    injectedLanguage,       injectedSiteUrl,        injectedRootPrefix,
    injectedCanonicalUrl,
    injectedSlug,           injectedCollection,     injectedSummary,
    injectedAuthor,         injectedDateIso,        injectedDateDisplay,
    injectedPageKind,       injectedTaxonomy,       injectedTerm,
    injectedTermSlug,       injectedTermUrl,        injectedPageNumber,
    injectedTotalPages,     injectedPrevPageUrl,    injectedNextPageUrl,
    injectedFirstPageUrl,   injectedLastPageUrl,    injectedPrevPostUrl,
    injectedPrevPostTitle,  injectedNextPostUrl,    injectedNextPostTitle,
    injectedSharedTagCount};

/// @brief Generated values that only exist on some page kinds. The soundness
/// pass treats them as provided everywhere so one layout can mention optional
/// navigation values without warning on pages that do not use them.
inline constexpr std::array<std::string_view, 15> optionalGeneratedValues{
    injectedTaxonomy,     injectedTerm,          injectedTermSlug,
    injectedTermUrl,      injectedPageNumber,    injectedTotalPages,
    injectedPrevPageUrl,  injectedNextPageUrl,   injectedFirstPageUrl,
    injectedLastPageUrl,  injectedPrevPostUrl,   injectedPrevPostTitle,
    injectedNextPostUrl,  injectedNextPostTitle, injectedSharedTagCount};

/// @brief Returns whether a collection name is reserved for a generated value
/// or list.
/// @param name Collection name to test.
/// @return true when the name may not be used as a collection.
inline bool isReservedCollectionName(std::string_view name) {
  static constexpr std::array<std::string_view, 6> structuralNames{
      "nav", "tags", "entries", "related", "url", "path"};
  return std::ranges::find(injectedValueNames, name) !=
             injectedValueNames.end() ||
         std::ranges::find(structuralNames, name) != structuralNames.end();
}

/// @brief Where a page came from. Standalone pages are declared under
/// `pages:`; collection entries are lowered from `collections:`.
enum class PageKind {
  Standalone,
  CollectionEntry,
  TaxonomyTerm,
  Pagination,
};

/// @brief Ordering applied to a collection's injected list.
enum class CollectionSort { Config, DateDesc, DateAsc, Title };

/// @brief A normalized tag: display form plus URL-safe slug.
struct Tag {
  std::string name;
  std::string slug;
};

struct NavLink {
  std::string text;
  std::string href;
};

struct ListEntry {
  std::string name;
  std::map<std::string, std::string> data;
};

struct Element {
  std::string snippet;
  std::map<std::string, std::string> values;
  std::optional<std::map<std::string, std::vector<ListEntry>>> lists;
  std::optional<std::string> from;
  std::map<std::string, std::vector<Element>> slots;
};

/// @brief Visits an element and every nested slot element in document order.
/// @tparam Fn Callable accepting `const Element &`.
/// @param element Root element.
/// @param fn Callback invoked once per element.
template <typename Fn>
void visitElementTree(const Element &element, Fn &&fn) {
  fn(element);
  for (const auto &[slotName, children] : element.slots) {
    static_cast<void>(slotName);
    for (const Element &child : children) {
      visitElementTree(child, fn);
    }
  }
}

/// @brief One entry declared under a collection. Expanded into a Page by
/// expandCollections; never rendered directly.
struct CollectionEntry {
  std::string slug;
  std::string path; ///< Empty means the collection permalink is used.
  std::string title;
  std::string date; ///< Validated YYYY-MM-DD.
  std::string description;
  std::string summary; ///< Empty means description.
  std::string author;  ///< Empty means the site author.
  std::string layout;  ///< Empty means the collection layout.
  std::optional<std::string> from;
  std::vector<Element> elements;
  std::vector<std::string> tags; ///< Display forms, normalized on expansion.
  std::map<std::string, std::string> values; ///< Extra scalar entry keys.
  bool draft{false};
};

/// @brief One tag-like taxonomy configured at the site level.
struct TaxonomyConfig {
  std::string name;
  std::vector<std::string> collections;
  std::string permalink;
  std::string layout{"tag"};
  std::string title{"{term}"};
  std::string description;
};

/// @brief Pagination settings for one collection.
struct PaginationConfig {
  size_t pageSize{1};
  std::string firstPath;
  std::string permalink;
  std::string layout{"postList"};
  std::string title; ///< Empty means the generated default.
  std::string description;
};

/// @brief A named group of explicit entries.
struct Collection {
  std::string name;
  std::string layout{"page"};
  std::string bodySnippet;
  std::string permalink;
  CollectionSort sort{CollectionSort::Config};
  size_t related{0};
  std::optional<PaginationConfig> paginate;
  std::vector<CollectionEntry> entries;
};

/// @brief Stable template spelling for a page's origin.
/// @param kind Page origin.
/// @return One of standalone, collectionEntry, taxonomyTerm, pagination.
inline std::string_view pageKindName(PageKind kind) {
  switch (kind) {
  case PageKind::Standalone:
    return "standalone";
  case PageKind::CollectionEntry:
    return "collectionEntry";
  case PageKind::TaxonomyTerm:
    return "taxonomyTerm";
  case PageKind::Pagination:
    return "pagination";
  }
  return "standalone";
}

struct Page {
  // Route and origin.
  std::string path;
  PageKind kind{PageKind::Standalone};

  // Metadata.
  std::string title;
  std::string date;
  std::string description;
  std::string summary;
  std::string author;
  std::string layout{"page"};
  std::string collection; ///< Empty for standalone pages.
  std::string slug;       ///< Empty for standalone pages.
  std::vector<Tag> tags;
  bool draft{false};

  // Generated-page context. Taxonomy fields are set on TaxonomyTerm pages;
  // pagination fields are set on Pagination pages.
  std::string taxonomy;
  std::string term;
  std::string termSlug;
  std::string paginationCollection;
  std::string paginationFirstPath;
  size_t pageNumber{0};
  size_t totalPages{0};

  // Composition.
  std::map<std::string, std::string> values;
  std::map<std::string, std::vector<Element>> slots;
  std::vector<Element> elements;
};

/// @brief Atom feed generation settings. Presence of the optional in
/// SiteConfig enables the feed.
struct FeedConfig {
  std::string path{"feed.xml"};
  size_t limit{20}; ///< 0 means unlimited.
  std::vector<std::string> collections; ///< Empty means every collection.
};

/// @brief Sitemap generation settings. Presence enables the sitemap.
struct SitemapConfig {
  std::string path{"sitemap.xml"};
};

struct SiteConfig {
  std::string title;
  std::string url;
  std::string language{"en"};
  std::string author;
  std::string description;
  std::string image;
  std::string dateFormat{"{day} {monthName} {year}"};
  std::vector<NavLink> nav;
  std::vector<Page> pages;
  std::vector<Collection> collections; ///< Declaration order preserved.
  std::vector<TaxonomyConfig> taxonomies; ///< Declaration order preserved.
  bool jsonLd{false};
  bool openGraph{false};
  std::optional<FeedConfig> feed;
  std::optional<SitemapConfig> sitemap;
  std::map<std::string, std::vector<Element>> slots;
};

/// @brief Every value name the generator injects for a site, with
/// jsonLd/openGraph present only while their feature flag is on.
/// @param site Parsed site config.
/// @return The injected value names.
inline std::set<std::string> generatorProvidedValues(const SiteConfig &site) {
  std::set<std::string> names;
  for (const std::string_view name : injectedValueNames) {
    if (name == injectedJsonLd && !site.jsonLd) {
      continue;
    }
    if (name == injectedOpenGraph && !site.openGraph) {
      continue;
    }
    names.emplace(name);
  }
  return names;
}

struct LinkCheckResult {
  std::string sourcePage;
  std::string linkTarget;
  std::string hint;
};

/// @brief Diagnostic severity. Errors make the output invalid; warnings are
/// quality or maintenance findings that only fail in strict mode.
enum class Severity { Error, Warning };

struct MetadataWarning {
  std::string page;
  std::string field;
  std::string message;
  Severity severity{Severity::Warning};
  std::string hint;
};

/// @brief A general non-link warning with a source path.
struct AuditWarning {
  std::string source;
  std::string message;
  std::string hint;
};

/// @brief One template soundness finding.
struct SoundnessWarning {
  std::string snippet{}; ///< Snippet stem, empty for config-derived findings.
  size_t line{0};        ///< 0 when unknown.
  size_t column{0};      ///< 0 when unknown.
  std::string name{};    ///< Value or list name involved.
  bool missing{true};    ///< true when referenced but never provided.
  bool isSlot{false};    ///< Finding concerns a {{slot name}} structural slot.
  Severity severity{Severity::Warning};
  std::string hint{}; ///< Optional context added by the reporting site.
};

/// @brief Findings gathered once and shared by the build path and doctor.
struct AuditReport {
  std::vector<LinkCheckResult> brokenLinks;
  std::vector<MetadataWarning> metadataWarnings;
  std::vector<SoundnessWarning> soundnessWarnings;
  std::vector<std::string> orphanProse;  ///< Prose files no element references.
  std::vector<AuditWarning> warnings;     ///< Other source-level warnings.
  std::vector<std::string> outputErrors;  ///< Feed/sitemap validation failures.

  /// @brief Number of findings that invalidate the output.
  /// @return Error count.
  [[nodiscard]] size_t errorCount() const {
    size_t count = brokenLinks.size() + outputErrors.size();
    for (const MetadataWarning &warning : metadataWarnings) {
      if (warning.severity == Severity::Error) {
        ++count;
      }
    }
    for (const SoundnessWarning &warning : soundnessWarnings) {
      if (warning.severity == Severity::Error) {
        ++count;
      }
    }
    return count;
  }

  /// @brief Number of non-fatal findings.
  /// @return Warning count.
  [[nodiscard]] size_t warningCount() const {
    size_t count = orphanProse.size() + warnings.size();
    for (const MetadataWarning &warning : metadataWarnings) {
      if (warning.severity == Severity::Warning) {
        ++count;
      }
    }
    for (const SoundnessWarning &warning : soundnessWarnings) {
      if (warning.severity == Severity::Warning) {
        ++count;
      }
    }
    return count;
  }

  /// @brief Whether the output is invalid.
  /// @return true when any error was found.
  [[nodiscard]] bool hasErrors() const { return errorCount() > 0; }

  /// @brief Whether any non-fatal finding was found.
  /// @return true when any warning was found.
  [[nodiscard]] bool hasWarnings() const { return warningCount() > 0; }
};

} // namespace s3g
