// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "core/build_error.hpp"
#include "core/filesystem.hpp"
#include "config/site.hpp"
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace s3g {

/// @brief A validated calendar date.
struct IsoDate {
  int year{0};
  unsigned month{0};
  unsigned day{0};
};

/// @brief Parses a strict ISO 8601 calendar date (YYYY-MM-DD).
/// @param date Candidate date string.
/// @return The parsed date, or nullopt when the shape or calendar is invalid.
std::optional<IsoDate> parseIsoDate(std::string_view date);

/// @brief Returns whether a string is a valid ISO 8601 calendar date.
/// @param date Candidate date string.
/// @return true when the date exists on the calendar.
bool isValidIsoDate(std::string_view date);

/// @brief Validates a site-level date format string.
/// @param format Literal text plus supported {token} placeholders.
/// @return void on success, or the offending token.
std::expected<void, BuildError> validateDateFormat(std::string_view format);

/// @brief Formats an ISO date with the site's token-based format.
/// @param date Raw YYYY-MM-DD date.
/// @param format Format validated by validateDateFormat.
/// @return The formatted date, or an empty string for an empty/invalid date.
std::string formatDate(std::string_view date, std::string_view format);

/// @brief Trims surrounding ASCII whitespace.
/// @param value Text to trim.
/// @return The trimmed text.
std::string trimAscii(std::string_view value);

/// @brief Normalizes a tag display form into its URL slug.
/// @param tag Display form.
/// @return Lowercase [a-z0-9-] slug, or an empty string when nothing remains.
std::string slugifyTag(std::string_view tag);

/// @brief Normalizes and deduplicates an entry's tags.
/// @param tags Display forms as written in the config.
/// @return Normalized tags, or an error when a tag normalizes to nothing.
std::expected<std::vector<Tag>, BuildError>
normalizeTags(const std::vector<std::string> &tags);

/// @brief Validates an absolute http(s) URL with a non-empty authority.
/// @param url URL to validate.
/// @param fieldName Name used in failure messages.
/// @param forbidQueryOrFragment Whether '?' and '#' are rejected.
/// @return void on success, or the failure reason.
std::expected<void, BuildError>
validateAbsoluteHttpUrl(std::string_view url, std::string_view fieldName,
                        bool forbidQueryOrFragment);

/// @brief Validates a collection permalink pattern.
/// @param pattern Pattern containing {slug} and optional date placeholders.
/// @return void on success, or the failure reason.
std::expected<void, BuildError> validatePermalink(std::string_view pattern);

/// @brief Expands a collection permalink for one entry.
/// @param pattern Pattern validated by validatePermalink.
/// @param collection Owning collection.
/// @param entry Entry supplying slug and date.
/// @return The expanded relative output path, or the failure reason.
std::expected<std::string, BuildError>
expandPermalink(std::string_view pattern, const Collection &collection,
                const CollectionEntry &entry);

/// @brief Percent-encodes each path segment with the RFC 3986 unreserved set.
/// @param path Slash-separated relative path.
/// @return Encoded path with '/' preserved.
std::string percentEncodePath(std::string_view path);

/// @brief Decodes percent escapes in a URL path.
/// @param path Percent-encoded path.
/// @return The decoded path, or an error for a malformed escape.
std::expected<std::string, BuildError> decodeUrlPath(std::string_view path);

/// @brief Returns whether a link target points inside the generated site.
/// Scheme-prefixed URLs and #anchors are treated as external.
/// @param target Raw link target.
/// @return true for relative or root-absolute internal targets.
bool isInternalLink(std::string_view target);

/// @brief Resolves target relative to the page that links to it.
/// @param fromPage Output path of the linking page.
/// @param target Site-relative output path of the destination.
/// @return A percent-encoded relative URL.
std::string relativeUrl(std::string_view fromPage, std::string_view target);

/// @brief Normalizes a site base URL by stripping trailing slashes.
/// @param base Configured site URL.
/// @return The base URL without a trailing slash.
std::string normalizeSiteUrl(std::string_view base);

/// @brief Builds an absolute URL from a site base and a relative path.
/// @param base Configured site URL; empty produces an empty result.
/// @param path Site-relative output path.
/// @return The absolute, percent-encoded URL.
std::string absoluteUrl(std::string_view base, std::string_view path);

/// @brief Returns a collection's entries in its configured order.
/// @param site Parsed site config.
/// @param collection Collection whose list is requested.
/// @return Pointers into site.pages, sorted per collection.sort.
std::vector<const Page *> sortedCollectionPages(const SiteConfig &site,
                                                const Collection &collection);

/// @brief Finds a declared collection by name.
/// @param site Parsed site config.
/// @param name Collection name.
/// @return The collection, or nullptr when absent.
const Collection *findCollection(const SiteConfig &site, std::string_view name);

/// @brief Lowers every collection entry into an ordinary Page.
/// @param site Site config to expand in place.
/// @param includeDrafts Whether draft entries are published.
/// @return void on success, or the first validation failure.
std::expected<void, BuildError> expandCollections(SiteConfig &site,
                                                  bool includeDrafts);

/// @brief Validates a taxonomy permalink pattern.
/// @param pattern Pattern containing {term} and optional {taxonomy}.
/// @return void on success, or the failure reason.
std::expected<void, BuildError>
validateTaxonomyPermalink(std::string_view pattern);

/// @brief Validates the token vocabulary of a taxonomy title or description.
/// @param text Pattern containing {term}, {termSlug} and/or {taxonomy}.
/// @param fieldName Name used in failure messages.
/// @return void on success, or the failure reason.
std::expected<void, BuildError>
validateTaxonomyText(std::string_view text, std::string_view fieldName);

/// @brief Expands a taxonomy permalink for one term slug.
/// @param taxonomy Owning taxonomy.
/// @param termSlug Normalized term slug.
/// @return The expanded relative output path, or the failure reason.
std::expected<std::string, BuildError>
expandTaxonomyPermalink(const TaxonomyConfig &taxonomy,
                        std::string_view termSlug);

/// @brief Expands taxonomy title/description tokens for one term.
/// @param pattern Pattern validated by validateTaxonomyText.
/// @param taxonomy Owning taxonomy.
/// @param term Display name and slug of the term.
/// @return The expanded text.
std::string expandTaxonomyText(std::string_view pattern,
                               const TaxonomyConfig &taxonomy,
                               const Tag &term);

/// @brief Validates a pagination permalink pattern.
/// @param pattern Pattern containing {page}.
/// @return void on success, or the failure reason.
std::expected<void, BuildError>
validatePaginationPermalink(std::string_view pattern);

/// @brief Validates the token vocabulary of a pagination title/description.
/// @param text Pattern containing {page}, {totalPages} and/or {collection}.
/// @param fieldName Name used in failure messages.
/// @return void on success, or the failure reason.
std::expected<void, BuildError>
validatePaginationText(std::string_view text, std::string_view fieldName);

/// @brief Expands a pagination page path for a one-based page number.
/// @param config Pagination settings.
/// @param pageNumber One-based page number.
/// @return The expanded relative output path, or the failure reason.
std::expected<std::string, BuildError>
expandPaginationPath(const PaginationConfig &config, size_t pageNumber);

/// @brief Expands pagination title/description tokens.
/// @param pattern Pattern validated by validatePaginationText.
/// @param collection Source collection name.
/// @param pageNumber One-based page number.
/// @param totalPages Total number of pages.
/// @return The expanded text.
std::string expandPaginationText(std::string_view pattern,
                                 std::string_view collection,
                                 size_t pageNumber, size_t totalPages);

/// @brief Lowers every derived taxonomy term into a Page.
/// @param site Site config with expanded collection entries.
/// @return void on success, or the first validation failure.
std::expected<void, BuildError> expandTaxonomies(SiteConfig &site);

/// @brief Lowers every collection pagination page into a Page.
/// @param site Site config with expanded collection entries.
/// @return void on success, or the first validation failure.
std::expected<void, BuildError> expandPagination(SiteConfig &site);

} // namespace s3g
