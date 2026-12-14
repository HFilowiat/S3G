// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "config/yaml.hpp"
#include "config/content.hpp"
#include "output/feed.hpp"
#include "core/filesystem.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <expected>
#include <glaze/core/reflect.hpp>
#include <glaze/forward.hpp>
#include <glaze/glaze.hpp> // for glz::generic
#include <glaze/json/generic_fwd.hpp>
#include <glaze/yaml.hpp>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <system_error>
#include <utility>

namespace s3g {
namespace {

bool isScalar(const glz::generic &value) {
  return value.is_string() || value.is_boolean() || value.is_number();
}

std::string scalarToString(const glz::generic &value);

// Reads mapping fields in declaration order, stopping at first failure so the
// reported error stays the earliest problem. Optional readers leave their
// output untouched when the key is absent.
class FieldReader {
public:
  FieldReader(const glz::generic::object_t &object, std::string &error)
      : object_{object}, error_{error} {}

  FieldReader &requireString(std::string_view key, std::string &out,
                             std::string_view missingError) {
    const glz::generic *value = raw(key);
    if (value == nullptr || !value->is_string()) {
      fail(missingError);
    } else {
      out = value->get<std::string>();
    }
    return *this;
  }

  FieldReader &optionalString(std::string_view key, std::string &out,
                              std::string_view typeError) {
    const glz::generic *value = raw(key);
    if (value == nullptr) {
      return *this;
    }
    if (!value->is_string()) {
      fail(typeError);
    } else {
      out = value->get<std::string>();
    }
    return *this;
  }

  FieldReader &optionalBool(std::string_view key, bool &out,
                            std::string_view typeError) {
    const glz::generic *value = raw(key);
    if (value == nullptr) {
      return *this;
    }
    if (!value->is_boolean()) {
      fail(typeError);
    } else {
      out = value->get<bool>();
    }
    return *this;
  }

  FieldReader &optionalSize(std::string_view key, size_t &out,
                            std::string_view typeError) {
    const glz::generic *value = raw(key);
    if (value == nullptr) {
      return *this;
    }
    if (!value->is_number()) {
      fail(typeError);
      return *this;
    }
    const double number = value->get<double>();
    constexpr double kMaxSize = static_cast<double>(
        std::numeric_limits<size_t>::max());
    if (!std::isfinite(number) || number < 0.0 || number > kMaxSize ||
        std::floor(number) != number) {
      fail(typeError);
      return *this;
    }
    out = static_cast<size_t>(number);
    return *this;
  }

  FieldReader &requireArray(std::string_view key,
                            const glz::generic::array_t *&out,
                            std::string_view missingError) {
    const glz::generic *value = raw(key);
    if (value == nullptr || !value->is_array()) {
      out = nullptr;
      fail(missingError);
    } else {
      out = &value->get<glz::generic::array_t>();
    }
    return *this;
  }

  FieldReader &optionalArray(std::string_view key,
                             const glz::generic::array_t *&out,
                             std::string_view typeError) {
    const glz::generic *value = raw(key);
    out = nullptr;
    if (value == nullptr) {
      return *this;
    }
    if (!value->is_array()) {
      fail(typeError);
    } else {
      out = &value->get<glz::generic::array_t>();
    }
    return *this;
  }

  // Once a read fails, return nullptr to suppress cascading errors.
  const glz::generic *raw(std::string_view key) const {
    if (!ok_) {
      return nullptr;
    }
    const auto found = object_.find(key);
    return found == object_.end() ? nullptr : &found->second;
  }

  bool ok() const { return ok_; }

private:
  void fail(std::string_view message) {
    if (ok_) {
      error_ = std::string{message};
      ok_ = false;
    }
  }

  const glz::generic::object_t &object_;
  std::string &error_;
  bool ok_{true};
};

template <size_t Size>
bool isKnownKey(const std::array<std::string_view, Size> &keys,
                std::string_view key) {
  return std::ranges::find(keys, key) != keys.end();
}

bool requireObject(const glz::generic &node, std::string_view subject,
                   const glz::generic::object_t *&out, std::string &error) {
  if (!node.is_object()) {
    error = std::string{subject} + " must be a mapping";
    return false;
  }
  out = &node.get<glz::generic::object_t>();
  return true;
}

template <size_t Size>
bool rejectUnknownKeys(const glz::generic::object_t &object,
                       const std::array<std::string_view, Size> &keys,
                       std::string_view label, std::string_view context,
                       std::string &error) {
  for (const std::pair<std::string, glz::generic> &entry : object) {
    if (!isKnownKey(keys, entry.first)) {
      error = "unknown " + std::string{label} + " key '" + entry.first + "'" +
              std::string{context};
      return false;
    }
  }
  return true;
}

bool collectExtraValues(const glz::generic::object_t &object,
                        std::span<const std::string_view> knownKeys,
                        std::map<std::string, std::string> &out,
                        std::string_view scope, std::string &error) {
  for (const std::pair<std::string, glz::generic> &entry : object) {
    const std::string &key = entry.first;
    if (std::ranges::find(knownKeys, key) != knownKeys.end()) {
      continue;
    }
    if (!isScalar(entry.second)) {
      error = std::string{scope} + " key '" + key +
              "' must be a scalar (string, number, boolean)";
      return false;
    }
    out[key] = scalarToString(entry.second);
  }
  return true;
}

// Shortest representation: 1.0 -> "1", 0.25 -> "0.25", 1e20 -> "1e+20".
std::string numberToString(double number) {
  std::array<char, 64> buffer{};
  const std::to_chars_result result =
      std::to_chars(buffer.data(), buffer.data() + buffer.size(), number);
  if (result.ec == std::errc{}) {
    return std::string(buffer.data(), result.ptr);
  }
  return std::to_string(number);
}

std::string scalarToString(const glz::generic &value) {
  if (value.is_string()) {
    return value.get<std::string>();
  }
  if (value.is_boolean()) {
    return value.get<bool>() ? "true" : "false";
  }
  return numberToString(value.get<double>());
}

bool convertListEntry(const glz::generic &node, ListEntry &out,
                      std::string &error) {
  if (!node.is_object()) {
    error = "list entry must be a mapping";
    return false;
  }

  const glz::generic::object_t &object = node.get<glz::generic::object_t>();

  out.name.clear();
  FieldReader reader{object, error};
  reader.optionalString("name", out.name,
                        "list entry key 'name' must be a string");
  if (!reader.ok()) {
    return false;
  }

  if (object.contains("data")) {
    if (!object.at("data").is_object()) {
      error = "list entry key 'data' must be a mapping";
      return false;
    }

    const glz::generic::object_t &dataObject =
        object.at("data").get<glz::generic::object_t>();
    for (const auto &pair : dataObject) {
      if (!isScalar(pair.second)) {
        error = "list entry 'data' values must be scalars";
        return false;
      }

      out.data[pair.first] = scalarToString(pair.second);
    }
  }
  return true;
}

bool convertElement(const glz::generic &node, Element &out, std::string &error);

bool convertSlots(const glz::generic &node,
                  std::map<std::string, std::vector<Element>> &out,
                  std::string &error) {
  if (!node.is_object()) {
    error = "key 'slots' must be a mapping of slot names to element lists";
    return false;
  }
  for (const std::pair<std::string, glz::generic> &entry :
       node.get<glz::generic::object_t>()) {
    const bool reserved =
        std::ranges::find(reservedSlots, entry.first) != reservedSlots.end();
    if (reserved) {
      error = "slot name '" + entry.first + "' is reserved";
      return false;
    }
    if (!entry.second.is_array()) {
      error = "slot '" + entry.first + "' must be a list of elements";
      return false;
    }
    for (const glz::generic &item : entry.second.get<glz::generic::array_t>()) {
      Element converted;
      if (!convertElement(item, converted, error)) {
        return false;
      }
      out[entry.first].push_back(std::move(converted));
    }
  }
  return true;
}

bool convertElement(const glz::generic &node, Element &out,
                    std::string &error) {
  if (!node.is_object()) {
    error = "element must be a mapping";
    return false;
  }
  const glz::generic::object_t &object = node.get<glz::generic::object_t>();
  FieldReader reader{object, error};
  reader.requireString("snippet", out.snippet,
                       "element requires string key 'snippet'");
  if (!reader.ok()) {
    return false;
  }

  for (const std::pair<std::string, glz::generic> &entry : object) {
    const std::string &key = entry.first;
    const glz::generic &value = entry.second;
    if (key == "snippet") {
      continue;
    }
    if (key == "slots") {
      if (!convertSlots(value, out.slots, error)) {
        return false;
      }
      continue;
    }
    if (key == "lists") {
      if (!value.is_object()) {
        error =
            "element key 'lists' must be a mapping of list names to entries";
        return false;
      }
      const glz::generic::object_t &listObject =
          value.get<glz::generic::object_t>();

      std::map<std::string, std::vector<ListEntry>> converted;
      for (const auto &listEntry : listObject) {
        const std::string &listName = listEntry.first;
        const glz::generic &listArray = listEntry.second;

        if (!listArray.is_array()) {
          error = "list '" + listName + "' must be an array of entries";
          return false;
        }

        std::vector<ListEntry> entries;
        for (const glz::generic &item :
             listArray.get<glz::generic::array_t>()) {
          ListEntry entry;
          if (!convertListEntry(item, entry, error)) {
            return false;
          }
          entries.push_back(std::move(entry));
        }

        // Keep empty lists registered under their name so template soundness
        // checking can see the reference is provided. #each/#when already render
        // nothing for an empty list.
        converted[listName] = std::move(entries);
      }

      if (!converted.empty()) {
        out.lists = std::move(converted);
      }
      continue;
    }

    if (key == "from") {
      if (!value.is_string()) {
        error = "element key 'from' must be a string";
        return false;
      }

      std::string fromPath = value.get<std::string>();
      const std::expected<void, BuildError> relative =
          validateRelativePath(fromPath, "element 'from' path");
      if (!relative) {
        error = relative.error().formatted();
        return false;
      }
      out.from = std::move(fromPath);
      continue;
    }

    if (!isScalar(value)) {
      error = "element key '" + key +
              "' must be a scalar (string, number, boolean)";
      return false;
    }
    out.values[key] = scalarToString(value);
  }
  return true;
}

bool convertNavLink(const glz::generic &node, NavLink &out,
                    std::string &error) {
  if (!node.is_object()) {
    error = "nav entries must be mappings";
    return false;
  }
  const glz::generic::object_t &object = node.get<glz::generic::object_t>();
  if (object.size() != 2 || !object.contains("text") ||
      !object.contains("href") || !object.at("text").is_string() ||
      !object.at("href").is_string()) {
    error = "nav entries require exactly the string keys 'text' and 'href'";
    return false;
  }
  out.text = object.at("text").get<std::string>();
  out.href = object.at("href").get<std::string>();
  return true;
}

bool convertTags(const glz::generic &node, std::vector<std::string> &out,
                 std::string &error) {
  if (!node.is_array()) {
    error = "entry key 'tags' must be a list of strings";
    return false;
  }
  for (const glz::generic &item : node.get<glz::generic::array_t>()) {
    if (!item.is_string()) {
      error = "entry key 'tags' must be a list of strings";
      return false;
    }
    out.push_back(item.get<std::string>());
  }
  return true;
}

bool convertCollectionEntry(const glz::generic &node, CollectionEntry &out,
                            std::string &error) {
  if (!node.is_object()) {
    error = "collection entries must be mappings";
    return false;
  }
  const glz::generic::object_t &object = node.get<glz::generic::object_t>();

  FieldReader reader{object, error};
  reader
      .optionalString("slug", out.slug, "entry key 'slug' must be a string")
      .optionalString("path", out.path, "entry key 'path' must be a string")
      .requireString("title", out.title,
                     "collection entry requires string key 'title'")
      .requireString("date", out.date,
                     "collection entry requires string key 'date'")
      .requireString("description", out.description,
                     "collection entry requires string key 'description'")
      .optionalString("summary", out.summary,
                      "entry key 'summary' must be a string")
      .optionalString("author", out.author,
                      "entry key 'author' must be a string")
      .optionalString("layout", out.layout,
                      "entry key 'layout' must be a string");
  if (!reader.ok()) {
    return false;
  }

  if (const glz::generic *tags = reader.raw("tags")) {
    if (!convertTags(*tags, out.tags, error)) {
      return false;
    }
  }

  if (const glz::generic *from = reader.raw("from")) {
    if (!from->is_string()) {
      error = "entry key 'from' must be a string";
      return false;
    }
    std::string fromPath = from->get<std::string>();
    const std::expected<void, BuildError> relative =
        validateRelativePath(fromPath, "entry 'from' path");
    if (!relative) {
      error = relative.error().formatted();
      return false;
    }
    out.from = std::move(fromPath);
  }

  const glz::generic::array_t *elements = nullptr;
  reader.optionalArray("elements", elements,
                       "entry key 'elements' must be a list of elements");
  if (!reader.ok()) {
    return false;
  }
  if (elements != nullptr) {
    if (elements->empty()) {
      error = "entry 'elements' must not be empty";
      return false;
    }
    for (const glz::generic &element : *elements) {
      Element converted;
      if (!convertElement(element, converted, error)) {
        return false;
      }
      out.elements.push_back(std::move(converted));
    }
  }

  reader.optionalBool("draft", out.draft,
                      "entry key 'draft' must be a boolean");
  if (!reader.ok()) {
    return false;
  }

  static constexpr std::array<std::string_view, 12> recognizedKeys{
      "slug",    "path", "title",    "date", "description", "summary",
      "author",  "layout", "tags",   "from", "elements",    "draft"};
  return collectExtraValues(object, recognizedKeys, out.values, "entry",
                            error);
}

bool convertPagination(const glz::generic &node, PaginationConfig &out,
                       std::string &error) {
  const glz::generic::object_t *objectPtr = nullptr;
  if (!requireObject(node, "collection key 'paginate'", objectPtr, error)) {
    return false;
  }
  const glz::generic::object_t &object = *objectPtr;
  static constexpr std::array<std::string_view, 6> recognizedKeys{
      "pageSize", "firstPath", "permalink", "layout", "title", "description"};
  if (!rejectUnknownKeys(object, recognizedKeys, "pagination", "", error)) {
    return false;
  }

  if (!object.contains("pageSize")) {
    error = "pagination requires integer key 'pageSize'";
    return false;
  }
  FieldReader reader{object, error};
  reader
      .optionalSize("pageSize", out.pageSize,
                    "pagination key 'pageSize' must be an integer >= 1")
      .requireString("firstPath", out.firstPath,
                     "pagination requires string key 'firstPath'")
      .requireString("permalink", out.permalink,
                     "pagination requires string key 'permalink'")
      .optionalString("layout", out.layout,
                      "pagination key 'layout' must be a string")
      .optionalString("title", out.title,
                      "pagination key 'title' must be a string")
      .optionalString("description", out.description,
                      "pagination key 'description' must be a string");
  if (!reader.ok()) {
    return false;
  }
  if (out.pageSize == 0) {
    error = "pagination key 'pageSize' must be an integer >= 1";
    return false;
  }
  if (out.layout.empty()) {
    error = "pagination key 'layout' must not be empty";
    return false;
  }
  if (object.contains("title") && out.title.empty()) {
    error = "pagination key 'title' must not be empty";
    return false;
  }
  const std::string titlePattern =
      out.title.empty() ? std::string{"{collection} — page {page} of "
                                      "{totalPages}"}
                        : out.title;
  const std::expected<void, BuildError> title =
      validatePaginationText(titlePattern, "pagination title");
  if (!title) {
    error = title.error().formatted();
    return false;
  }
  const std::expected<void, BuildError> description =
      validatePaginationText(out.description, "pagination description");
  if (!description) {
    error = description.error().formatted();
    return false;
  }
  const std::expected<void, BuildError> firstPath =
      validateOutputPath(out.firstPath, "pagination firstPath");
  if (!firstPath) {
    error = firstPath.error().formatted();
    return false;
  }
  const std::expected<void, BuildError> permalink =
      validatePaginationPermalink(out.permalink);
  if (!permalink) {
    error = permalink.error().formatted();
    return false;
  }
  return true;
}

bool convertTaxonomy(const glz::generic &node, const std::string &name,
                     TaxonomyConfig &out, std::string &error) {
  if (name.empty()) {
    error = "taxonomy name must not be empty";
    return false;
  }
  const std::string subject = "taxonomy '" + name + "'";
  const glz::generic::object_t *objectPtr = nullptr;
  if (!requireObject(node, subject, objectPtr, error)) {
    return false;
  }
  out.name = name;
  const glz::generic::object_t &object = *objectPtr;
  static constexpr std::array<std::string_view, 5> recognizedKeys{
      "collections", "permalink", "layout", "title", "description"};
  if (!rejectUnknownKeys(object, recognizedKeys, "taxonomy",
                         " in taxonomy '" + name + "'", error)) {
    return false;
  }

  FieldReader reader{object, error};
  reader
      .requireString("permalink", out.permalink,
                     "taxonomy '" + name +
                         "' requires string key 'permalink'")
      .optionalString("layout", out.layout,
                      "taxonomy key 'layout' must be a string")
      .optionalString("title", out.title,
                      "taxonomy key 'title' must be a string")
      .optionalString("description", out.description,
                      "taxonomy key 'description' must be a string");
  if (!reader.ok()) {
    return false;
  }

  const glz::generic::array_t *collections = nullptr;
  reader.requireArray("collections", collections,
                      "taxonomy '" + name +
                          "' requires list key 'collections'");
  if (!reader.ok()) {
    return false;
  }
  if (collections->empty()) {
    error = "taxonomy '" + name + "' key 'collections' must not be empty";
    return false;
  }
  for (const glz::generic &item : *collections) {
    if (!item.is_string()) {
      error = "taxonomy '" + name +
              "' key 'collections' must be a list of collection names";
      return false;
    }
    out.collections.push_back(item.get<std::string>());
  }

  if (out.layout.empty()) {
    error = "taxonomy '" + name + "' key 'layout' must not be empty";
    return false;
  }
  if (object.contains("title") && out.title.empty()) {
    error = "taxonomy '" + name + "' key 'title' must not be empty";
    return false;
  }
  const std::expected<void, BuildError> permalink =
      validateTaxonomyPermalink(out.permalink);
  if (!permalink) {
    error = "taxonomy '" + name + "': " + permalink.error().formatted();
    return false;
  }
  const std::expected<void, BuildError> title =
      validateTaxonomyText(out.title, "taxonomy title");
  if (!title) {
    error = "taxonomy '" + name + "': " + title.error().formatted();
    return false;
  }
  const std::expected<void, BuildError> description =
      validateTaxonomyText(out.description, "taxonomy description");
  if (!description) {
    error = "taxonomy '" + name + "': " + description.error().formatted();
    return false;
  }
  return true;
}

bool convertCollection(const glz::generic &node, const std::string &name,
                       Collection &out, std::string &error) {
  const std::string subject = "collection '" + name + "'";
  const glz::generic::object_t *objectPtr = nullptr;
  if (!requireObject(node, subject, objectPtr, error)) {
    return false;
  }
  const glz::generic::object_t &object = *objectPtr;

  static constexpr std::array<std::string_view, 7> recognizedKeys{
      "layout", "bodySnippet", "permalink", "sort", "related", "paginate",
      "entries"};
  if (!rejectUnknownKeys(object, recognizedKeys, "collection",
                         " in collection '" + name + "'", error)) {
    return false;
  }

  out.name = name;

  FieldReader reader{object, error};
  std::string sortName{"config"};
  reader.optionalString("layout", out.layout,
                        "collection key 'layout' must be a string");
  if (!reader.ok()) {
    return false;
  }
  if (out.layout.empty()) {
    error = "collection '" + name + "' key 'layout' must not be empty";
    return false;
  }

  reader.requireString("bodySnippet", out.bodySnippet,
                       "collection '" + name +
                           "' requires string key 'bodySnippet'");
  if (!reader.ok()) {
    return false;
  }
  if (out.bodySnippet.empty()) {
    error = "collection '" + name + "' key 'bodySnippet' must not be empty";
    return false;
  }

  reader
      .requireString("permalink", out.permalink,
                     "collection '" + name +
                         "' requires string key 'permalink'")
      .optionalString("sort", sortName,
                      "collection key 'sort' must be a string");
  if (!reader.ok()) {
    return false;
  }

  static constexpr std::array<
      std::pair<std::string_view, CollectionSort>, 4>
      kSortNames{{
          {"config", CollectionSort::Config},
          {"date-desc", CollectionSort::DateDesc},
          {"date-asc", CollectionSort::DateAsc},
          {"title", CollectionSort::Title},
      }};
  const auto sort = std::ranges::find_if(
      kSortNames, [&](const auto &candidate) {
        return candidate.first == sortName;
      });
  if (sort == kSortNames.end()) {
    error = "collection '" + name + "' has unknown sort '" + sortName +
            "' (expected config, date-desc, date-asc or title)";
    return false;
  }
  out.sort = sort->second;

  reader.optionalSize("related", out.related,
                      "collection key 'related' must be a non-negative "
                      "integer");
  if (!reader.ok()) {
    return false;
  }
  if (object.contains("paginate")) {
    PaginationConfig pagination;
    if (!convertPagination(object.at("paginate"), pagination, error)) {
      error = "collection '" + name + "': " + error;
      return false;
    }
    out.paginate = std::move(pagination);
  }

  const glz::generic::array_t *entries = nullptr;
  reader.requireArray("entries", entries,
                      "collection '" + name + "' requires list key 'entries'");
  if (!reader.ok()) {
    return false;
  }
  if (entries->empty()) {
    error = "collection '" + name + "' key 'entries' must not be empty";
    return false;
  }
  for (const glz::generic &entry : *entries) {
    CollectionEntry converted;
    if (!convertCollectionEntry(entry, converted, error)) {
      error = "collection '" + name + "': " + error;
      return false;
    }
    out.entries.push_back(std::move(converted));
  }

  return true;
}

bool convertFeed(const glz::generic &node, FeedConfig &out,
                 std::string &error) {
  const glz::generic::object_t *objectPtr = nullptr;
  if (!requireObject(node, "config key 'feed'", objectPtr, error)) {
    return false;
  }
  const glz::generic::object_t &object = *objectPtr;
  static constexpr std::array<std::string_view, 3> recognizedKeys{
      "path", "limit", "collections"};
  if (!rejectUnknownKeys(object, recognizedKeys, "feed", "", error)) {
    return false;
  }

  FieldReader reader{object, error};
  reader.optionalString("path", out.path,
                        "feed key 'path' must be a string")
      .optionalSize("limit", out.limit,
                    "feed key 'limit' must be a non-negative integer");
  if (!reader.ok()) {
    return false;
  }
  if (out.path.empty()) {
    error = "feed key 'path' must not be empty";
    return false;
  }
  const std::expected<void, BuildError> path =
      validateXmlOutputPath(out.path, "feed path");
  if (!path) {
    error = path.error().formatted();
    return false;
  }

  const glz::generic::array_t *collections = nullptr;
  reader.optionalArray("collections", collections,
                       "feed key 'collections' must be a list of collection "
                       "names");
  if (!reader.ok()) {
    return false;
  }
  if (collections != nullptr) {
    if (collections->empty()) {
      error = "feed key 'collections' must not be empty";
      return false;
    }
    for (const glz::generic &item : *collections) {
      if (!item.is_string()) {
        error = "feed key 'collections' must be a list of collection names";
        return false;
      }
      out.collections.push_back(item.get<std::string>());
    }
  }
  return true;
}

bool convertSitemap(const glz::generic &node, SitemapConfig &out,
                    std::string &error) {
  const glz::generic::object_t *objectPtr = nullptr;
  if (!requireObject(node, "config key 'sitemap'", objectPtr, error)) {
    return false;
  }
  const glz::generic::object_t &object = *objectPtr;
  static constexpr std::array<std::string_view, 1> recognizedKeys{"path"};
  if (!rejectUnknownKeys(object, recognizedKeys, "sitemap", "", error)) {
    return false;
  }

  FieldReader reader{object, error};
  reader.optionalString("path", out.path,
                        "sitemap key 'path' must be a string");
  if (!reader.ok()) {
    return false;
  }
  if (out.path.empty()) {
    error = "sitemap key 'path' must not be empty";
    return false;
  }
  const std::expected<void, BuildError> path =
      validateXmlOutputPath(out.path, "sitemap path");
  if (!path) {
    error = path.error().formatted();
    return false;
  }
  return true;
}

bool convertPage(const glz::generic &node, Page &out, std::string &error) {

  if (!node.is_object()) {
    error = "pages must be mappings";
    return false;
  }

  const glz::generic::object_t &object = node.get<glz::generic::object_t>();

  FieldReader reader{object, error};
  reader.requireString("path", out.path, "page requires string key 'path'");
  if (!reader.ok()) {
    return false;
  }

  const std::expected<void, BuildError> relative =
      validateRelativePath(out.path, "page path");
  if (!relative) {
    error = relative.error().formatted();
    return false;
  }

  reader
      .requireString("title", out.title, "page requires string key 'title'")
      .optionalString("date", out.date, "page key 'date' must be a string")
      .optionalString("description", out.description,
                      "page key 'description' must be a string");
  if (!reader.ok()) {
    return false;
  }

  const glz::generic::array_t *elements = nullptr;
  reader.requireArray("elements", elements,
                      "page requires list key 'elements'");
  if (!reader.ok()) {
    return false;
  }

  if (elements->empty()) {
    error = "page 'elements' must not be empty";
    return false;
  }

  for (const glz::generic &element : *elements) {
    Element converted;
    if (!convertElement(element, converted, error)) {
      return false;
    }
    out.elements.push_back(std::move(converted));
  }

  if (object.contains("slots")) {
    if (!convertSlots(object.at("slots"), out.slots, error)) {
      return false;
    }
  }

  // Extra scalar keys become page-level template values, matching unknown
  // element keys.
  static constexpr std::array<std::string_view, 6> recognizedKeys{
      "path", "title", "date", "description", "elements", "slots"};
  return collectExtraValues(object, recognizedKeys, out.values, "page", error);
}

bool convertSiteConfig(const glz::generic &node, SiteConfig &out,
                       std::string &error) {
  const glz::generic::object_t *objectPtr = nullptr;
  if (!requireObject(node, "config", objectPtr, error)) {
    return false;
  }
  const glz::generic::object_t &object = *objectPtr;

  static constexpr std::array<std::string_view, 16> recognizedKeys{
      "title",  "url",        "language",  "author",    "description",
      "image",  "dateFormat", "nav",       "pages",     "collections",
      "jsonLd", "openGraph",  "feed",      "sitemap",   "slots",
      "taxonomies"};
  if (!rejectUnknownKeys(object, recognizedKeys, "config", "", error)) {
    return false;
  }

  FieldReader reader{object, error};
  reader
      .requireString("title", out.title, "config requires string key 'title'")
      .optionalString("url", out.url, "config key 'url' must be a string")
      .optionalString("language", out.language,
                      "config key 'language' must be a string");
  if (!reader.ok()) {
    return false;
  }
  if (out.language.empty()) {
    error = "config key 'language' must not be empty";
    return false;
  }

  reader
      .optionalString("author", out.author,
                      "config key 'author' must be a string")
      .optionalString("description", out.description,
                      "config key 'description' must be a string")
      .optionalString("image", out.image,
                      "config key 'image' must be a string")
      .optionalString("dateFormat", out.dateFormat,
                      "config key 'dateFormat' must be a string");
  if (!reader.ok()) {
    return false;
  }

  if (object.contains("image")) {
    const std::expected<void, BuildError> image =
        validateAbsoluteHttpUrl(out.image, "config key 'image'", false);
    if (!image) {
      error = image.error().formatted();
      return false;
    }
  }

  const std::expected<void, BuildError> dateFormat =
      validateDateFormat(out.dateFormat);
  if (!dateFormat) {
    error = dateFormat.error().formatted();
    return false;
  }

  reader
      .optionalBool("jsonLd", out.jsonLd,
                    "config key 'jsonLd' must be a boolean")
      .optionalBool("openGraph", out.openGraph,
                    "config key 'openGraph' must be a boolean");
  if (!reader.ok()) {
    return false;
  }

  if (object.contains("feed")) {
    FeedConfig feed;
    if (!convertFeed(object.at("feed"), feed, error)) {
      return false;
    }
    out.feed = std::move(feed);
  }
  if (object.contains("sitemap")) {
    SitemapConfig sitemap;
    if (!convertSitemap(object.at("sitemap"), sitemap, error)) {
      return false;
    }
    out.sitemap = std::move(sitemap);
  }

  const glz::generic::array_t *nav = nullptr;
  reader.optionalArray("nav", nav, "config key 'nav' must be a list");
  if (!reader.ok()) {
    return false;
  }
  if (nav != nullptr) {
    for (const glz::generic &entry : *nav) {
      NavLink converted;
      if (!convertNavLink(entry, converted, error)) {
        return false;
      }
      out.nav.push_back(std::move(converted));
    }
  }

  if (object.contains("slots")) {
    if (!convertSlots(object.at("slots"), out.slots, error)) {
      return false;
    }
  }

  const glz::generic::array_t *pages = nullptr;
  reader.requireArray("pages", pages, "config requires list key 'pages'");
  if (!reader.ok()) {
    return false;
  }
  if (pages->empty()) {
    error = "config 'pages' must not be empty";
    return false;
  }

  for (const glz::generic &page : *pages) {
    Page converted;
    if (!convertPage(page, converted, error)) {
      return false;
    }
    out.pages.push_back(std::move(converted));
  }

  if (object.contains("collections")) {
    const glz::generic &collections = object.at("collections");
    if (!collections.is_object()) {
      error = "config key 'collections' must be a mapping";
      return false;
    }
    for (const std::pair<std::string, glz::generic> &entry :
         collections.get<glz::generic::object_t>()) {
      Collection converted;
      if (!convertCollection(entry.second, entry.first, converted, error)) {
        return false;
      }
      out.collections.push_back(std::move(converted));
    }
  }

  if (object.contains("taxonomies")) {
    const glz::generic &taxonomies = object.at("taxonomies");
    if (!taxonomies.is_object()) {
      error = "config key 'taxonomies' must be a mapping";
      return false;
    }
    std::set<std::string> taxonomyNames;
    for (const std::pair<std::string, glz::generic> &entry :
         taxonomies.get<glz::generic::object_t>()) {
      TaxonomyConfig converted;
      if (!convertTaxonomy(entry.second, entry.first, converted, error)) {
        return false;
      }
      if (!taxonomyNames.insert(converted.name).second) {
        error = "duplicate taxonomy name '" + converted.name + "'";
        return false;
      }
      if (converted.name == "nav") {
        error = "taxonomy name 'nav' is reserved";
        return false;
      }
      const auto collection = std::ranges::find_if(
          out.collections, [&](const Collection &candidate) {
            return candidate.name == converted.name;
          });
      if (collection != out.collections.end()) {
        error = "taxonomy name '" + converted.name +
                "' collides with collection name '" + converted.name + "'";
        return false;
      }
      for (const std::string &collectionName : converted.collections) {
        const auto found = std::ranges::find_if(
            out.collections, [&](const Collection &candidate) {
              return candidate.name == collectionName;
            });
        if (found == out.collections.end()) {
          error = "taxonomy '" + converted.name +
                  "' references unknown collection '" + collectionName + "'";
          return false;
        }
      }
      out.taxonomies.push_back(std::move(converted));
    }
  }

  if (out.feed) {
    for (const std::string &name : out.feed->collections) {
      const auto found = std::ranges::find_if(
          out.collections,
          [&](const Collection &collection) { return collection.name == name; });
      if (found == out.collections.end()) {
        error = "feed collection '" + name + "' does not exist";
        return false;
      }
    }
    out.feed->path = comparisonPath(out.feed->path);
  }
  if (out.sitemap) {
    out.sitemap->path = comparisonPath(out.sitemap->path);
  }

  return true;
}

} // namespace

std::expected<ParsedSite, BuildError>
parseConfigWithGraph(std::string_view path, bool includeDrafts) {
  glz::generic node;
  std::string buffer;
  const glz::error_ctx error = glz::read_file_yaml(node, path, buffer);
  if (error) {
    return std::unexpected(BuildError{std::string{"failed to parse YAML: "} +
                                      glz::format_error(error, node)});
  }
  SiteConfig site;
  std::string conversionError;
  if (!convertSiteConfig(node, site, conversionError)) {
    return std::unexpected(BuildError{"invalid config: " + conversionError});
  }
  const std::expected<void, BuildError> expanded =
      expandCollections(site, includeDrafts);
  if (!expanded) {
    return std::unexpected(
        BuildError{"invalid config: " + expanded.error().formatted()});
  }
  const std::expected<void, BuildError> taxonomies = expandTaxonomies(site);
  if (!taxonomies) {
    return std::unexpected(
        BuildError{"invalid config: " + taxonomies.error().formatted()});
  }
  const std::expected<void, BuildError> pagination = expandPagination(site);
  if (!pagination) {
    return std::unexpected(
        BuildError{"invalid config: " + pagination.error().formatted()});
  }

  // The graph owns pointers into the heap-allocated site, so it stays valid
  // when ParsedSite is moved out of this function.
  std::unique_ptr<SiteConfig> stable =
      std::make_unique<SiteConfig>(std::move(site));
  SiteGraph graph{*stable};

  // Feed and sitemap rules depend on the expanded page set: collisions with
  // pages and "at least one selected entry" can only be checked here.
  const std::vector<std::string> outputErrors =
      validateWebOutputs(*stable, graph);
  if (!outputErrors.empty()) {
    return std::unexpected(BuildError{"invalid config: " + outputErrors[0]});
  }
  return ParsedSite{std::move(stable), std::move(graph)};
}

std::expected<SiteConfig, BuildError> parseConfig(std::string_view path,
                                                  bool includeDrafts) {
  std::expected<ParsedSite, BuildError> parsed =
      parseConfigWithGraph(path, includeDrafts);
  if (!parsed) {
    return std::unexpected(parsed.error());
  }
  return std::move(*parsed->site);
}

} // namespace s3g
