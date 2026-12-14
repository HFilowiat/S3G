// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "config/content.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <filesystem>
#include <set>
#include <span>
#include <string>
#include <utility>

namespace s3g {
namespace {

constexpr std::array<std::string_view, 12> kMonthNames{
    "January", "February", "March",     "April",   "May",      "June",
    "July",    "August",   "September", "October", "November", "December"};

constexpr std::array<std::string_view, 12> kMonthShortNames{
    "Jan", "Feb", "Mar", "Apr", "May", "Jun",
    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

constexpr std::array<std::string_view, 7> kWeekdayNames{
    "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday",
    "Saturday"};

constexpr std::array<std::string_view, 7> kWeekdayShortNames{
    "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

void appendTwoDigits(unsigned value, std::string &out) {
  if (value < 10) {
    out.push_back('0');
  }
  out += std::to_string(value);
}

// Sunday-based weekday index (0-6).
size_t weekdayIndex(const IsoDate &date) {
  const std::chrono::year_month_day ymd{
      std::chrono::year{date.year}, std::chrono::month{date.month},
      std::chrono::day{date.day}};
  return static_cast<size_t>(
      std::chrono::weekday{std::chrono::sys_days{ymd}}.c_encoding());
}

void emitYear(const IsoDate &date, std::string &out) {
  out += std::to_string(date.year);
}
void emitMonth(const IsoDate &date, std::string &out) {
  appendTwoDigits(date.month, out);
}
void emitDay(const IsoDate &date, std::string &out) {
  appendTwoDigits(date.day, out);
}
void emitMonthName(const IsoDate &date, std::string &out) {
  out += kMonthNames.at(date.month - 1);
}
void emitMonthShort(const IsoDate &date, std::string &out) {
  out += kMonthShortNames.at(date.month - 1);
}
void emitWeekdayName(const IsoDate &date, std::string &out) {
  out += kWeekdayNames.at(weekdayIndex(date));
}
void emitWeekdayShort(const IsoDate &date, std::string &out) {
  out += kWeekdayShortNames.at(weekdayIndex(date));
}

struct DateTokenSpec {
  std::string_view name;
  void (*emit)(const IsoDate &, std::string &);
};

constexpr std::array<DateTokenSpec, 7> kDateTokens{{
    {"year", emitYear},
    {"month", emitMonth},
    {"day", emitDay},
    {"monthName", emitMonthName},
    {"monthShort", emitMonthShort},
    {"weekdayName", emitWeekdayName},
    {"weekdayShort", emitWeekdayShort},
}};

const DateTokenSpec *findDateToken(std::string_view token) {
  const auto found =
      std::ranges::find(kDateTokens, token, &DateTokenSpec::name);
  return found == kDateTokens.end() ? nullptr : &*found;
}

bool isKnownDateToken(std::string_view token) {
  return findDateToken(token) != nullptr;
}

BuildError dateTokenError(std::string_view token) {
  return BuildError{"dateFormat: unknown token '{" + std::string{token} + "}'"};
}

struct BracedToken {
  size_t open;
  size_t close;
  std::string_view text;
};

// Stops at the first structural error or the first error returned by onToken.
template <typename OnToken>
std::expected<void, BuildError>
scanBracedTokens(std::string_view input, std::string_view fieldName,
                 OnToken &&onToken) {
  for (size_t index = 0; index < input.size();) {
    if (input[index] != '{' && input[index] != '}') {
      ++index;
      continue;
    }
    if (input[index] == '}') {
      return std::unexpected(BuildError{std::string{fieldName} +
                                        ": unexpected '}'"});
    }
    const size_t end = input.find('}', index + 1);
    if (end == std::string_view::npos) {
      return std::unexpected(BuildError{std::string{fieldName} +
                                        ": unclosed '{'"});
    }
    const std::expected<void, BuildError> result =
        onToken(BracedToken{index, end,
                            input.substr(index + 1, end - index - 1)});
    if (!result) {
      return result;
    }
    index = end + 1;
  }
  return {};
}

// Unknown tokens are copied verbatim.
template <typename Replace>
std::string expandBracedTokens(std::string_view pattern, Replace &&replace) {
  std::string out;
  out.reserve(pattern.size() + 16);
  for (size_t index = 0; index < pattern.size();) {
    if (pattern[index] != '{') {
      out.push_back(pattern[index]);
      ++index;
      continue;
    }
    const size_t end = pattern.find('}', index + 1);
    if (end == std::string_view::npos) {
      out.append(pattern.substr(index));
      break;
    }
    const std::string_view token = pattern.substr(index + 1, end - index - 1);
    if (!replace(token, out)) {
      out.append(pattern.substr(index, end - index + 1));
    }
    index = end + 1;
  }
  return out;
}

std::expected<void, BuildError>
validateAllowedTokens(std::string_view pattern, std::string_view fieldName,
                      std::span<const std::string_view> allowed) {
  return scanBracedTokens(
      pattern, fieldName,
      [&](const BracedToken &token) -> std::expected<void, BuildError> {
        if (token.text.empty() ||
            token.text.find('{') != std::string_view::npos) {
          return std::unexpected(BuildError{std::string{fieldName} +
                                            ": invalid token '{" +
                                            std::string{token.text} + "}'"});
        }
        if (std::ranges::find(allowed, token.text) == allowed.end()) {
          return std::unexpected(BuildError{std::string{fieldName} +
                                            ": unknown token '{" +
                                            std::string{token.text} + "}'"});
        }
        return {};
      });
}

struct TokenValue {
  std::string_view name;
  std::string_view value;
};

std::string expandTokenValues(std::string_view pattern,
                              std::span<const TokenValue> values) {
  return expandBracedTokens(
      pattern, [&](std::string_view token, std::string &out) {
        const auto found = std::ranges::find(values, token, &TokenValue::name);
        if (found == values.end()) {
          return false;
        }
        out += found->value;
        return true;
      });
}

std::string twoDigits(unsigned value) {
  std::string out;
  appendTwoDigits(value, out);
  return out;
}

// RFC 3986 unreserved byte.
bool isUnreserved(unsigned char value) {
  return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') ||
         (value >= '0' && value <= '9') || value == '-' || value == '.' ||
         value == '_' || value == '~';
}

// True only for non-empty input of ASCII decimal digits.
bool allDigits(std::string_view text) {
  return !text.empty() &&
         std::ranges::all_of(text, [](char value) {
           return value >= '0' && value <= '9';
         });
}

// Returns -1 when the character is not hexadecimal.
int hexValue(char value) {
  if (value >= '0' && value <= '9') {
    return value - '0';
  }
  if (value >= 'a' && value <= 'f') {
    return value - 'a' + 10;
  }
  if (value >= 'A' && value <= 'F') {
    return value - 'A' + 10;
  }
  return -1;
}

std::expected<void, BuildError> validateSlug(std::string_view slug) {
  if (slug.empty()) {
    return std::unexpected(BuildError{"slug must not be empty"});
  }
  if (slug.find('/') != std::string_view::npos ||
      slug.find('\\') != std::string_view::npos ||
      slug.find("..") != std::string_view::npos) {
    return std::unexpected(
        BuildError{"slug '" + std::string{slug} +
                   "' must not contain '/', '\\' or '..'"});
  }
  return {};
}

std::expected<void, BuildError>
validatePermalinkTokens(std::string_view pattern) {
  static constexpr std::array<std::string_view, 5> allowed{
      "slug", "collection", "year", "month", "day"};
  return validateAllowedTokens(pattern, "permalink", allowed);
}

std::string entryLabel(const CollectionEntry &entry) {
  constexpr std::array<const std::string CollectionEntry::*, 3> kFields{
      &CollectionEntry::slug, &CollectionEntry::path,
      &CollectionEntry::title};
  for (const std::string CollectionEntry::*field : kFields) {
    if (!(entry.*field).empty()) {
      return entry.*field;
    }
  }
  return "entry";
}

} // namespace

std::optional<IsoDate> parseIsoDate(std::string_view date) {
  if (date.size() != 10 || date[4] != '-' || date[7] != '-') {
    return std::nullopt;
  }
  if (!allDigits(date.substr(0, 4)) || !allDigits(date.substr(5, 2)) ||
      !allDigits(date.substr(8, 2))) {
    return std::nullopt;
  }
  const auto digits = [](std::string_view run) {
    int value = 0;
    for (const char character : run) {
      value = value * 10 + (character - '0');
    }
    return value;
  };
  const IsoDate parsed{
      .year = digits(date.substr(0, 4)),
      .month = static_cast<unsigned>(digits(date.substr(5, 2))),
      .day = static_cast<unsigned>(digits(date.substr(8, 2)))};
  const std::chrono::year_month_day ymd{
      std::chrono::year{parsed.year}, std::chrono::month{parsed.month},
      std::chrono::day{parsed.day}};
  if (!ymd.ok()) {
    return std::nullopt;
  }
  return parsed;
}

bool isValidIsoDate(std::string_view date) {
  return parseIsoDate(date).has_value();
}

std::expected<void, BuildError> validateDateFormat(std::string_view format) {
  return scanBracedTokens(
      format, "dateFormat",
      [](const BracedToken &token) -> std::expected<void, BuildError> {
        if (token.text.empty()) {
          return std::unexpected(BuildError{"dateFormat: empty token '{}'"});
        }
        if (token.text.find('{') != std::string_view::npos) {
          return std::unexpected(
              BuildError{"dateFormat: nested '{' in token '{" +
                         std::string{token.text} + "}'"});
        }
        if (!isKnownDateToken(token.text)) {
          return std::unexpected(dateTokenError(token.text));
        }
        return {};
      });
}

std::string formatDate(std::string_view date, std::string_view format) {
  const std::optional<IsoDate> parsed = parseIsoDate(date);
  if (!parsed) {
    return "";
  }
  return expandBracedTokens(
      format, [&](std::string_view token, std::string &out) {
        const DateTokenSpec *spec = findDateToken(token);
        if (spec == nullptr) {
          return false;
        }
        spec->emit(*parsed, out);
        return true;
      });
}

std::string trimAscii(std::string_view value) {
  size_t first = 0;
  while (first < value.size() &&
         std::isspace(static_cast<unsigned char>(value[first])) != 0) {
    ++first;
  }
  size_t last = value.size();
  while (last > first &&
         std::isspace(static_cast<unsigned char>(value[last - 1])) != 0) {
    --last;
  }
  return std::string{value.substr(first, last - first)};
}

std::string slugifyTag(std::string_view tag) {
  std::string slug;
  bool pendingDash = false;
  for (const char raw : trimAscii(tag)) {
    unsigned char character = static_cast<unsigned char>(raw);
    if (character >= 'A' && character <= 'Z') {
      character = static_cast<unsigned char>(character - 'A' + 'a');
    }
    if (character == ' ' || character == '_' || character == '\t' ||
        character == '\n' || character == '\r') {
      character = '-';
    }
    if ((character >= 'a' && character <= 'z') ||
        (character >= '0' && character <= '9')) {
      if (pendingDash && !slug.empty()) {
        slug.push_back('-');
      }
      pendingDash = false;
      slug.push_back(static_cast<char>(character));
    } else if (character == '-') {
      pendingDash = true;
    }
  }
  return slug;
}

std::expected<std::vector<Tag>, BuildError>
normalizeTags(const std::vector<std::string> &tags) {
  std::vector<Tag> normalized;
  std::set<std::string> seen;
  for (const std::string &tag : tags) {
    Tag converted{.name = trimAscii(tag), .slug = slugifyTag(tag)};
    if (converted.slug.empty()) {
      return std::unexpected(BuildError{"tag '" + tag +
                                        "' normalizes to an empty slug"});
    }
    if (seen.insert(converted.slug).second) {
      normalized.push_back(std::move(converted));
    }
  }
  return normalized;
}

std::expected<void, BuildError>
validateAbsoluteHttpUrl(std::string_view url, std::string_view fieldName,
                        bool forbidQueryOrFragment) {
  if (url.empty()) {
    return std::unexpected(BuildError{std::string{fieldName} +
                                      " must not be empty"});
  }
  for (const char raw : url) {
    const unsigned char character = static_cast<unsigned char>(raw);
    if (character <= 0x20 || character == 0x7F) {
      return std::unexpected(BuildError{std::string{fieldName} +
                                        " must not contain whitespace or "
                                        "control characters"});
    }
  }

  const auto startsWithIgnoreCase = [](std::string_view text,
                                       std::string_view prefix) {
    if (text.size() < prefix.size()) {
      return false;
    }
    for (size_t index = 0; index < prefix.size(); ++index) {
      const unsigned char left = static_cast<unsigned char>(text[index]);
      const unsigned char right = static_cast<unsigned char>(prefix[index]);
      if (std::tolower(left) != std::tolower(right)) {
        return false;
      }
    }
    return true;
  };
  size_t authorityStart = 0;
  if (startsWithIgnoreCase(url, "http://")) {
    authorityStart = 7;
  } else if (startsWithIgnoreCase(url, "https://")) {
    authorityStart = 8;
  } else {
    return std::unexpected(
        BuildError{std::string{fieldName} +
                   " must be an absolute http or https URL"});
  }

  if (forbidQueryOrFragment &&
      (url.find('?') != std::string_view::npos ||
       url.find('#') != std::string_view::npos)) {
    return std::unexpected(BuildError{std::string{fieldName} +
                                      " must not contain a query or fragment"});
  }

  const size_t authorityEnd = url.find_first_of("/?#", authorityStart);
  const std::string_view authority =
      url.substr(authorityStart, authorityEnd == std::string_view::npos
                                     ? std::string_view::npos
                                     : authorityEnd - authorityStart);
  if (authority.empty()) {
    return std::unexpected(BuildError{std::string{fieldName} +
                                      " must include a host"});
  }
  return {};
}

std::expected<void, BuildError> validatePermalink(std::string_view pattern) {
  const std::expected<void, BuildError> output =
      validateOutputPath(pattern, "permalink");
  if (!output) {
    return output;
  }
  if (pattern.find("{slug}") == std::string_view::npos) {
    return std::unexpected(BuildError{"permalink '" + std::string{pattern} +
                                      "' must contain '{slug}'"});
  }
  return validatePermalinkTokens(pattern);
}

std::expected<std::string, BuildError>
expandPermalink(std::string_view pattern, const Collection &collection,
                const CollectionEntry &entry) {
  const std::expected<void, BuildError> valid = validatePermalink(pattern);
  if (!valid) {
    return std::unexpected(valid.error());
  }
  const std::optional<IsoDate> date = parseIsoDate(entry.date);
  if (!date) {
    return std::unexpected(BuildError{"invalid date '" + entry.date +
                                      "' (expected YYYY-MM-DD)"});
  }

  const std::string year = std::to_string(date->year);
  const std::string month = twoDigits(date->month);
  const std::string day = twoDigits(date->day);
  const std::array<TokenValue, 5> values{{{"slug", entry.slug},
                                          {"collection", collection.name},
                                          {"year", year},
                                          {"month", month},
                                          {"day", day}}};
  std::string expanded = expandTokenValues(pattern, values);

  const std::expected<void, BuildError> output =
      validateOutputPath(expanded, "expanded permalink");
  if (!output) {
    return std::unexpected(output.error());
  }
  return expanded;
}

std::string percentEncodePath(std::string_view path) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  std::string encoded;
  encoded.reserve(path.size());
  for (const char character : path) {
    const unsigned char byte = static_cast<unsigned char>(character);
    if (byte == '/') {
      encoded.push_back('/');
    } else if (isUnreserved(byte)) {
      encoded.push_back(character);
    } else {
      const unsigned value = byte;
      encoded.push_back('%');
      encoded.push_back(kHex[(value >> 4U) & 0x0Fu]);
      encoded.push_back(kHex[value & 0x0Fu]);
    }
  }
  return encoded;
}

std::expected<std::string, BuildError> decodeUrlPath(std::string_view path) {
  std::string decoded;
  decoded.reserve(path.size());
  for (size_t index = 0; index < path.size(); ++index) {
    if (path[index] != '%') {
      decoded.push_back(path[index]);
      continue;
    }
    if (index + 2 >= path.size()) {
      return std::unexpected(
          BuildError{"invalid percent escape in '" + std::string{path} + "'"});
    }
    const int high = hexValue(path[index + 1]);
    const int low = hexValue(path[index + 2]);
    if (high < 0 || low < 0) {
      return std::unexpected(
          BuildError{"invalid percent escape in '" + std::string{path} + "'"});
    }
    const unsigned value =
        (static_cast<unsigned>(high) << 4U) | static_cast<unsigned>(low);
    decoded.push_back(static_cast<char>(value));
    index += 2;
  }
  return decoded;
}

namespace {

bool isAsciiAlpha(char character) {
  return (character >= 'a' && character <= 'z') ||
         (character >= 'A' && character <= 'Z');
}

bool isAsciiAlnum(char character) {
  return isAsciiAlpha(character) || (character >= '0' && character <= '9');
}

} // namespace

bool isInternalLink(std::string_view target) {
  if (target.empty() || target.front() == '#' || target.starts_with("//")) {
    return false;
  }
  const size_t colon = target.find(':');
  if (colon != std::string_view::npos && colon > 0 && isAsciiAlpha(target[0])) {
    bool validScheme = true;
    for (size_t index = 1; index < colon; ++index) {
      const char character = target[index];
      if (!isAsciiAlnum(character) && character != '+' && character != '-' &&
          character != '.') {
        validScheme = false;
        break;
      }
    }
    if (validScheme) {
      return false;
    }
  }
  return true;
}

std::string relativeUrl(std::string_view fromPage, std::string_view target) {
  std::filesystem::path base =
      std::filesystem::path{std::string{fromPage}}.parent_path();
  if (base.empty()) {
    base = ".";
  }
  std::filesystem::path targetPath{std::string{target}};
  if (targetPath.is_absolute()) {
    targetPath = targetPath.relative_path();
  }
  const std::filesystem::path relative = targetPath.lexically_relative(base);
  if (relative.empty()) {
    return percentEncodePath(targetPath.generic_string());
  }
  return percentEncodePath(relative.generic_string());
}

std::string normalizeSiteUrl(std::string_view base) {
  std::string normalized{base};
  while (!normalized.empty() && normalized.back() == '/') {
    normalized.pop_back();
  }
  return normalized;
}

std::string absoluteUrl(std::string_view base, std::string_view path) {
  std::string normalized = normalizeSiteUrl(base);
  if (normalized.empty()) {
    return "";
  }
  const std::string encoded = percentEncodePath(path);
  if (encoded.empty()) {
    return normalized;
  }
  return normalized + "/" + encoded;
}

namespace {

// Tiebreaker by slug then path keeps sorts deterministic.
bool identityLess(const Page &left, const Page &right) {
  if (left.slug != right.slug) {
    return left.slug < right.slug;
  }
  return left.path < right.path;
}

template <typename PrimaryLess>
void sortPages(std::vector<const Page *> &pages, PrimaryLess primaryLess) {
  std::sort(pages.begin(), pages.end(),
            [&](const Page *left, const Page *right) {
              if (primaryLess(*left, *right)) {
                return true;
              }
              if (primaryLess(*right, *left)) {
                return false;
              }
              return identityLess(*left, *right);
            });
}

} // namespace

std::vector<const Page *> sortedCollectionPages(const SiteConfig &site,
                                                const Collection &collection) {
  std::vector<const Page *> pages;
  for (const Page &page : site.pages) {
    if (page.kind == PageKind::CollectionEntry &&
        page.collection == collection.name) {
      pages.push_back(&page);
    }
  }

  switch (collection.sort) {
  case CollectionSort::Config:
    break;
  case CollectionSort::DateDesc:
    sortPages(pages, [](const Page &left, const Page &right) {
      return left.date > right.date;
    });
    break;
  case CollectionSort::DateAsc:
    sortPages(pages, [](const Page &left, const Page &right) {
      return left.date < right.date;
    });
    break;
  case CollectionSort::Title:
    sortPages(pages, [](const Page &left, const Page &right) {
      return left.title < right.title;
    });
    break;
  }
  return pages;
}

namespace {

std::expected<void, BuildError>
validateCollection(const Collection &collection,
                   std::set<std::string> &collectionNames) {
  if (collection.name.empty()) {
    return std::unexpected(BuildError{"collection name must not be empty"});
  }
  if (isReservedCollectionName(collection.name)) {
    return std::unexpected(BuildError{"collection name '" + collection.name +
                                      "' is reserved"});
  }
  if (!collectionNames.insert(collection.name).second) {
    return std::unexpected(BuildError{"duplicate collection name '" +
                                      collection.name + "'"});
  }
  if (collection.bodySnippet.empty()) {
    return std::unexpected(BuildError{"collection '" + collection.name +
                                      "': bodySnippet must not be empty"});
  }
  if (collection.layout.empty()) {
    return std::unexpected(BuildError{"collection '" + collection.name +
                                      "': layout must not be empty"});
  }
  const std::expected<void, BuildError> permalink =
      validatePermalink(collection.permalink);
  if (!permalink) {
    return std::unexpected(BuildError{"collection '" + collection.name +
                                      "': " + permalink.error().formatted()});
  }
  if (collection.entries.empty()) {
    return std::unexpected(BuildError{"collection '" + collection.name +
                                      "' must have at least one entry"});
  }
  return {};
}

struct ResolvedEntry {
  std::string path;
  std::vector<Tag> tags;
};

std::expected<ResolvedEntry, BuildError>
resolveEntry(const Collection &collection, const CollectionEntry &entry,
             std::set<std::string> &slugs) {
  if (entry.slug.empty() && entry.path.empty()) {
    return std::unexpected(BuildError{"requires 'slug' or 'path'"});
  }
  if (!entry.slug.empty()) {
    const std::expected<void, BuildError> slug = validateSlug(entry.slug);
    if (!slug) {
      return std::unexpected(BuildError{slug.error().formatted()});
    }
    if (!slugs.insert(entry.slug).second) {
      return std::unexpected(BuildError{"duplicate slug '" + entry.slug + "'"});
    }
  }
  if (entry.title.empty()) {
    return std::unexpected(BuildError{"title must not be empty"});
  }
  if (entry.description.empty()) {
    return std::unexpected(BuildError{"description must not be empty"});
  }
  if (!isValidIsoDate(entry.date)) {
    return std::unexpected(BuildError{"invalid date '" + entry.date +
                                      "' (expected YYYY-MM-DD)"});
  }

  const bool hasFrom = entry.from.has_value();
  const bool hasElements = !entry.elements.empty();
  if (hasFrom && hasElements) {
    return std::unexpected(
        BuildError{"'from' and 'elements' are mutually exclusive"});
  }
  if (!hasFrom && !hasElements) {
    return std::unexpected(
        BuildError{"requires exactly one of 'from' or 'elements'"});
  }
  if (hasFrom) {
    const std::expected<void, BuildError> from =
        validateRelativePath(*entry.from, "from path");
    if (!from) {
      return std::unexpected(BuildError{from.error().formatted()});
    }
  }

  ResolvedEntry resolved;
  if (entry.path.empty()) {
    const std::expected<std::string, BuildError> expanded =
        expandPermalink(collection.permalink, collection, entry);
    if (!expanded) {
      return std::unexpected(BuildError{expanded.error().formatted()});
    }
    resolved.path = *expanded;
  } else {
    const std::expected<void, BuildError> valid =
        validateOutputPath(entry.path, "path");
    if (!valid) {
      return std::unexpected(BuildError{valid.error().formatted()});
    }
    resolved.path = entry.path;
  }

  const std::expected<std::vector<Tag>, BuildError> tags =
      normalizeTags(entry.tags);
  if (!tags) {
    return std::unexpected(BuildError{tags.error().formatted()});
  }
  resolved.tags = *tags;
  return resolved;
}

Page lowerEntry(const SiteConfig &site, const Collection &collection,
                const CollectionEntry &entry, ResolvedEntry resolved) {
  Page page;
  page.path = std::move(resolved.path);
  page.kind = PageKind::CollectionEntry;
  page.title = entry.title;
  page.date = entry.date;
  page.description = entry.description;
  page.summary = entry.summary.empty() ? entry.description : entry.summary;
  page.author = entry.author.empty() ? site.author : entry.author;
  page.layout = entry.layout.empty() ? collection.layout : entry.layout;
  page.collection = collection.name;
  page.slug = entry.slug;
  page.tags = std::move(resolved.tags);
  page.draft = entry.draft;
  page.values = entry.values;
  if (!entry.elements.empty()) {
    page.elements = entry.elements;
  } else {
    Element body;
    body.snippet = collection.bodySnippet;
    body.from = entry.from;
    page.elements.push_back(std::move(body));
  }
  return page;
}

} // namespace

std::expected<void, BuildError> expandCollections(SiteConfig &site,
                                                  bool includeDrafts) {
  std::set<std::string> collectionNames;
  std::set<std::string> outputPaths;
  for (const Page &page : site.pages) {
    outputPaths.insert(comparisonPath(page.path));
  }

  for (const Collection &collection : site.collections) {
    const std::expected<void, BuildError> valid =
        validateCollection(collection, collectionNames);
    if (!valid) {
      return valid;
    }

    std::set<std::string> slugs;
    for (const CollectionEntry &entry : collection.entries) {
      const std::string label = entryLabel(entry);
      const auto fail = [&](std::string message) {
        return std::unexpected(BuildError{"collection '" + collection.name +
                                          "' entry '" + label + "': " +
                                          std::move(message)});
      };

      std::expected<ResolvedEntry, BuildError> resolved =
          resolveEntry(collection, entry, slugs);
      if (!resolved) {
        return fail(resolved.error().formatted());
      }

      Page page = lowerEntry(site, collection, entry, std::move(*resolved));
      if (entry.draft && !includeDrafts) {
        continue;
      }
      if (!outputPaths.insert(comparisonPath(page.path)).second) {
        return fail("output path '" + page.path + "' is duplicated");
      }
      site.pages.push_back(std::move(page));
    }
  }
  return {};
}

namespace {

constexpr std::array<std::string_view, 2> kTaxonomyPermalinkTokens{"term",
                                                                   "taxonomy"};
constexpr std::array<std::string_view, 3> kTaxonomyTextTokens{
    "term", "termSlug", "taxonomy"};
constexpr std::array<std::string_view, 1> kPaginationPermalinkTokens{"page"};
constexpr std::array<std::string_view, 3> kPaginationTextTokens{
    "page", "totalPages", "collection"};

} // namespace

const Collection *findCollection(const SiteConfig &site, std::string_view name) {
  const auto found = std::ranges::find_if(
      site.collections,
      [&](const Collection &collection) { return collection.name == name; });
  return found == site.collections.end() ? nullptr : &*found;
}

std::expected<void, BuildError>
validateTaxonomyPermalink(std::string_view pattern) {
  const std::expected<void, BuildError> output =
      validateOutputPath(pattern, "taxonomy permalink");
  if (!output) {
    return output;
  }
  if (pattern.find("{term}") == std::string_view::npos) {
    return std::unexpected(BuildError{"taxonomy permalink '" +
                                      std::string{pattern} +
                                      "' must contain '{term}'"});
  }
  return validateAllowedTokens(pattern, "taxonomy permalink",
                        kTaxonomyPermalinkTokens);
}

std::expected<void, BuildError>
validateTaxonomyText(std::string_view text, std::string_view fieldName) {
  return validateAllowedTokens(text, fieldName, kTaxonomyTextTokens);
}

std::expected<std::string, BuildError>
expandTaxonomyPermalink(const TaxonomyConfig &taxonomy,
                        std::string_view termSlug) {
  const std::expected<void, BuildError> valid =
      validateTaxonomyPermalink(taxonomy.permalink);
  if (!valid) {
    return std::unexpected(valid.error());
  }
  const std::array<TokenValue, 2> values{{{"term", termSlug},
                                          {"taxonomy", taxonomy.name}}};
  std::string expanded = expandTokenValues(taxonomy.permalink, values);
  const std::expected<void, BuildError> output =
      validateOutputPath(expanded, "expanded taxonomy permalink");
  if (!output) {
    return std::unexpected(output.error());
  }
  return expanded;
}

std::string expandTaxonomyText(std::string_view pattern,
                               const TaxonomyConfig &taxonomy,
                               const Tag &term) {
  const std::array<TokenValue, 3> values{{{"term", term.name},
                                          {"termSlug", term.slug},
                                          {"taxonomy", taxonomy.name}}};
  return expandTokenValues(pattern, values);
}

std::expected<void, BuildError>
validatePaginationPermalink(std::string_view pattern) {
  const std::expected<void, BuildError> output =
      validateOutputPath(pattern, "pagination permalink");
  if (!output) {
    return output;
  }
  if (pattern.find("{page}") == std::string_view::npos) {
    return std::unexpected(BuildError{"pagination permalink '" +
                                      std::string{pattern} +
                                      "' must contain '{page}'"});
  }
  return validateAllowedTokens(pattern, "pagination permalink",
                        kPaginationPermalinkTokens);
}

std::expected<void, BuildError>
validatePaginationText(std::string_view text, std::string_view fieldName) {
  return validateAllowedTokens(text, fieldName, kPaginationTextTokens);
}

std::expected<std::string, BuildError>
expandPaginationPath(const PaginationConfig &config, size_t pageNumber) {
  const std::expected<void, BuildError> first =
      validateOutputPath(config.firstPath, "pagination firstPath");
  if (!first) {
    return std::unexpected(first.error());
  }
  if (pageNumber == 1) {
    return config.firstPath;
  }
  const std::expected<void, BuildError> valid =
      validatePaginationPermalink(config.permalink);
  if (!valid) {
    return std::unexpected(valid.error());
  }
  const std::string pageNumberText = std::to_string(pageNumber);
  const std::array<TokenValue, 1> values{{{"page", pageNumberText}}};
  std::string expanded = expandTokenValues(config.permalink, values);
  const std::expected<void, BuildError> output =
      validateOutputPath(expanded, "expanded pagination permalink");
  if (!output) {
    return std::unexpected(output.error());
  }
  return expanded;
}

std::string expandPaginationText(std::string_view pattern,
                                 std::string_view collection,
                                 size_t pageNumber, size_t totalPages) {
  const std::string page = std::to_string(pageNumber);
  const std::string total = std::to_string(totalPages);
  const std::array<TokenValue, 3> values{{{"page", page},
                                          {"totalPages", total},
                                          {"collection", collection}}};
  return expandTokenValues(pattern, values);
}

std::expected<void, BuildError> expandTaxonomies(SiteConfig &site) {
  std::set<std::string> taxonomyNames;
  std::set<std::string> outputPaths;
  for (const Page &page : site.pages) {
    outputPaths.insert(comparisonPath(page.path));
  }

  // Collect each collection's terms once to avoid rescanning pages for every
  // taxonomy that shares collections.
  std::map<std::string, std::map<std::string, std::string, std::less<>>,
           std::less<>>
      termsByCollection;
  for (const Page &page : site.pages) {
    if (page.kind != PageKind::CollectionEntry) {
      continue;
    }
    std::map<std::string, std::string, std::less<>> &terms =
        termsByCollection[page.collection];
    for (const Tag &tag : page.tags) {
      terms.try_emplace(tag.slug, tag.name);
    }
  }

  for (const TaxonomyConfig &taxonomy : site.taxonomies) {
    if (taxonomy.name.empty()) {
      return std::unexpected(BuildError{"taxonomy name must not be empty"});
    }
    if (!taxonomyNames.insert(taxonomy.name).second) {
      return std::unexpected(
          BuildError{"duplicate taxonomy name '" + taxonomy.name + "'"});
    }
    if (taxonomy.name == "nav") {
      return std::unexpected(
          BuildError{"taxonomy name 'nav' is reserved"});
    }
    if (findCollection(site, taxonomy.name) != nullptr) {
      return std::unexpected(BuildError{"taxonomy name '" + taxonomy.name +
                                        "' collides with a collection name"});
    }
    if (taxonomy.collections.empty()) {
      return std::unexpected(BuildError{"taxonomy '" + taxonomy.name +
                                        "' must list at least one collection"});
    }
    for (const std::string &collectionName : taxonomy.collections) {
      if (findCollection(site, collectionName) == nullptr) {
        return std::unexpected(BuildError{"taxonomy '" + taxonomy.name +
                                          "' references unknown collection '" +
                                          collectionName + "'"});
      }
    }
    const std::expected<void, BuildError> permalink =
        validateTaxonomyPermalink(taxonomy.permalink);
    if (!permalink) {
      return std::unexpected(BuildError{"taxonomy '" + taxonomy.name +
                                        "': " + permalink.error().formatted()});
    }
    if (taxonomy.layout.empty()) {
      return std::unexpected(BuildError{"taxonomy '" + taxonomy.name +
                                        "': layout must not be empty"});
    }
    const std::string titlePattern =
        taxonomy.title.empty() ? std::string{"{term}"} : taxonomy.title;
    const std::expected<void, BuildError> title =
        validateTaxonomyText(titlePattern, "taxonomy title");
    if (!title) {
      return std::unexpected(BuildError{"taxonomy '" + taxonomy.name +
                                        "': " + title.error().formatted()});
    }
    const std::expected<void, BuildError> description =
        validateTaxonomyText(taxonomy.description, "taxonomy description");
    if (!description) {
      return std::unexpected(BuildError{"taxonomy '" + taxonomy.name +
                                        "': " +
                                        description.error().formatted()});
    }

    std::map<std::string, std::string> terms;
    for (const std::string &collectionName : taxonomy.collections) {
      const auto found = termsByCollection.find(collectionName);
      if (found != termsByCollection.end()) {
        terms.insert(found->second.begin(), found->second.end());
      }
    }
    for (const auto &[slug, display] : terms) {
      const std::expected<std::string, BuildError> path =
          expandTaxonomyPermalink(taxonomy, slug);
      if (!path) {
        return std::unexpected(BuildError{"taxonomy '" + taxonomy.name +
                                          "' term '" + slug +
                                          "': " + path.error().formatted()});
      }
      if (!outputPaths.insert(comparisonPath(*path)).second) {
        return std::unexpected(BuildError{"taxonomy '" + taxonomy.name +
                                          "' term '" + slug +
                                          "': output path '" + *path +
                                          "' is duplicated"});
      }
      const Tag term{.name = display, .slug = slug};
      Page page;
      page.path = *path;
      page.kind = PageKind::TaxonomyTerm;
      page.title = expandTaxonomyText(titlePattern, taxonomy, term);
      page.description =
          expandTaxonomyText(taxonomy.description, taxonomy, term);
      page.summary = page.description;
      page.layout = taxonomy.layout;
      page.taxonomy = taxonomy.name;
      page.term = display;
      page.termSlug = slug;
      if (page.title.empty()) {
        return std::unexpected(BuildError{"taxonomy '" + taxonomy.name +
                                          "' term '" + slug +
                                          "': generated title is empty"});
      }
      site.pages.push_back(std::move(page));
    }
  }
  return {};
}

std::expected<void, BuildError> expandPagination(SiteConfig &site) {
  std::set<std::string> outputPaths;
  for (const Page &page : site.pages) {
    outputPaths.insert(comparisonPath(page.path));
  }

  std::map<std::string, size_t, std::less<>> collectionCounts;
  for (const Page &page : site.pages) {
    if (page.kind == PageKind::CollectionEntry && !page.collection.empty()) {
      ++collectionCounts[page.collection];
    }
  }

  for (const Collection &collection : site.collections) {
    if (!collection.paginate) {
      continue;
    }
    const PaginationConfig &config = *collection.paginate;
    if (config.pageSize == 0) {
      return std::unexpected(BuildError{"collection '" + collection.name +
                                        "': paginate.pageSize must be at "
                                        "least 1"});
    }
    const std::expected<void, BuildError> firstPath =
        validateOutputPath(config.firstPath, "pagination firstPath");
    if (!firstPath) {
      return std::unexpected(BuildError{"collection '" + collection.name +
                                        "': " +
                                        firstPath.error().formatted()});
    }
    const std::expected<void, BuildError> permalink =
        validatePaginationPermalink(config.permalink);
    if (!permalink) {
      return std::unexpected(BuildError{"collection '" + collection.name +
                                        "': " + permalink.error().formatted()});
    }
    if (config.layout.empty()) {
      return std::unexpected(BuildError{"collection '" + collection.name +
                                        "': paginate.layout must not be "
                                        "empty"});
    }
    const std::string titlePattern =
        config.title.empty()
            ? std::string{"{collection} — page {page} of {totalPages}"}
            : config.title;
    const std::expected<void, BuildError> title =
        validatePaginationText(titlePattern, "pagination title");
    if (!title) {
      return std::unexpected(BuildError{"collection '" + collection.name +
                                        "': " + title.error().formatted()});
    }
    const std::expected<void, BuildError> description =
        validatePaginationText(config.description, "pagination description");
    if (!description) {
      return std::unexpected(BuildError{"collection '" + collection.name +
                                        "': " +
                                        description.error().formatted()});
    }

    const size_t entryCount = collectionCounts[collection.name];
    const size_t totalPages =
        entryCount / config.pageSize + (entryCount % config.pageSize != 0 ? 1 : 0);
    const size_t pageTotal = totalPages == 0 ? 1 : totalPages;

    for (size_t pageNumber = 1; pageNumber <= pageTotal; ++pageNumber) {
      const std::expected<std::string, BuildError> path =
          expandPaginationPath(config, pageNumber);
      if (!path) {
        return std::unexpected(BuildError{"collection '" + collection.name +
                                          "': " + path.error().formatted()});
      }
      if (!outputPaths.insert(comparisonPath(*path)).second) {
        if (pageNumber == 1) {
          return std::unexpected(
              BuildError{"collection '" + collection.name +
                         "': paginate.firstPath '" + *path +
                         "' collides with an existing page; remove the page "
                         "or change paginate.firstPath"});
        }
        return std::unexpected(BuildError{"collection '" + collection.name +
                                          "': pagination output path '" +
                                          *path + "' is duplicated"});
      }
      Page page;
      page.path = *path;
      page.kind = PageKind::Pagination;
      page.title =
          expandPaginationText(titlePattern, collection.name, pageNumber,
                               pageTotal);
      page.description = expandPaginationText(
          config.description, collection.name, pageNumber, pageTotal);
      page.summary = page.description;
      page.layout = config.layout;
      page.collection = collection.name;
      page.paginationCollection = collection.name;
      page.paginationFirstPath = config.firstPath;
      page.pageNumber = pageNumber;
      page.totalPages = pageTotal;
      if (page.title.empty()) {
        return std::unexpected(BuildError{"collection '" + collection.name +
                                          "': generated pagination title is "
                                          "empty"});
      }
      site.pages.push_back(std::move(page));
    }
  }
  return {};
}

} // namespace s3g
