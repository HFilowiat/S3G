// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "yaml.hpp"
#include <array>
#include <charconv>
#include <expected>
#include <filesystem>
#include <glaze/core/reflect.hpp>
#include <glaze/forward.hpp>
#include <glaze/glaze.hpp> // for glz::generic
#include <glaze/json/generic_fwd.hpp>
#include <glaze/yaml.hpp>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <utility>

namespace s3g {
namespace {

/// @brief Returns whether a glaze value is a scalar.
/// @param value Value to check.
/// @return true if the value is a string, boolean or number.
bool isScalar(const glz::generic &value) {
  return value.is_string() || value.is_boolean() || value.is_number();
}

/// @brief Validates that a path is relative, non-empty, and contains no
/// directory traversal.
/// @param path Path to validate.
/// @param fieldName Name of the field for error messages.
/// @param error Set to a description of the problem on failure.
/// @return true on success, false on failure.
bool validateRelativePath(const std::filesystem::path &path,
                          const std::string &fieldName, std::string &error) {
  if (path.empty()) {
    error = fieldName + " must not be empty";
    return false;
  }
  if (path.is_absolute()) {
    error = fieldName + " must be relative";
    return false;
  }
  for (const std::filesystem::path &component : path) {
    if (component == "..") {
      error = fieldName + " must not contain '..'";
      return false;
    }
  }
  return true;
}

/// @brief Reads a required string mapping key.
/// @param object Mapping to read from.
/// @param key Key to read.
/// @param missingError Error set when the key is absent or not a string.
/// @param out Receives the value on success.
/// @param error Set to missingError on failure.
/// @return true on success, false on failure.
bool requireString(const glz::generic::object_t &object, const char *key,
                   const char *missingError, std::string &out,
                   std::string &error) {
  const auto found = object.find(key);
  if (found == object.end() || !found->second.is_string()) {
    error = missingError;
    return false;
  }
  out = found->second.get<std::string>();
  return true;
}

/// @brief Reads an optional string mapping key when present.
/// @param object Mapping to read from.
/// @param key Key to read.
/// @param typeError Error set when the value is present but not a string.
/// @param out Receives the value when present; untouched otherwise.
/// @param error Set to typeError on failure.
/// @return true on success or absence, false on failure.
bool getString(const glz::generic::object_t &object, const char *key,
               const char *typeError, std::string &out, std::string &error) {
  const auto found = object.find(key);
  if (found == object.end()) {
    return true;
  }
  if (!found->second.is_string()) {
    error = typeError;
    return false;
  }
  out = found->second.get<std::string>();
  return true;
}

/// @brief Reads an optional boolean mapping key when present.
/// @param object Mapping to read from.
/// @param key Key to read.
/// @param typeError Error set when the value is present but not a boolean.
/// @param out Receives the value when present; untouched otherwise.
/// @param error Set to typeError on failure.
/// @return true on success or absence, false on failure.
bool getBool(const glz::generic::object_t &object, const char *key,
             const char *typeError, bool &out, std::string &error) {
  const auto found = object.find(key);
  if (found == object.end()) {
    return true;
  }
  if (!found->second.is_boolean()) {
    error = typeError;
    return false;
  }
  out = found->second.get<bool>();
  return true;
}

/// @brief Formats a floating point value to a shorter string
/// representation: 1.0 -> "1", 0.25 -> "0.25", 1e20 -> "1e+20"
/// @param number Value to convert.
/// @return The shortest representation, or std::to_string on formatting error.
std::string numberToString(double number) {
  // NOTE: Perhaps I should add an user option to not shorten the floating
  // point, or at least let them choose it's lenght
  std::array<char, 64> buffer{};
  const std::to_chars_result result =
      std::to_chars(buffer.data(), buffer.data() + buffer.size(), number);
  if (result.ec == std::errc{}) {
    return std::string(buffer.data(), result.ptr);
  }
  return std::to_string(number);
}

/// @brief Converts a scalar glaze value to its string form.
/// @param value Scalar value to convert.
/// @return The string as is, "true"/"false" for booleans, or the
///         decimal string of a number.
std::string scalarToString(const glz::generic &value) {
  if (value.is_string()) {
    return value.get<std::string>();
  }
  if (value.is_boolean()) {
    return value.get<bool>() ? "true" : "false";
  }
  return numberToString(value.get<double>());
}

/// @brief Converts a YAML list entry into a ListEntry.
/// @param node YAML node expected to be a mapping
/// @param out ListEntry to fill in.
/// @param error Set to a description of the problem on failure
/// @return true on success, false on failure
bool convertListEntry(const glz::generic &node, ListEntry &out,
                      std::string &error) {
  if (!node.is_object()) {
    error = "list entry must be a mapping";
    return false;
  }

  const glz::generic::object_t &object = node.get<glz::generic::object_t>();

  out.name.clear();
  if (!getString(object, "name", "list entry key 'name' must be a string",
                 out.name, error)) {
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

/// @brief Converts a YAML element mapping into an Element.
/// @param node YAML node expected to be a mapping.
/// @param out Element to fill in.
/// @param error Set to a description of the problem on failure.
/// @return true on success, false on failure.
/// @brief Slot names the generator fills itself; configs may not use them.
const std::set<std::string> &reservedSlotNames() {
  static const std::set<std::string> names{"body", "navbar", "navLinks"};
  return names;
}

bool convertElement(const glz::generic &node, Element &out, std::string &error);

/// @brief Converts a YAML slots mapping into named element groups.
/// @param node YAML node expected to be a mapping of names to element lists.
/// @param out Slot map to fill in.
/// @param error Set to a description of the problem on failure.
/// @return true on success, false on failure.
bool convertSlots(const glz::generic &node,
                  std::map<std::string, std::vector<Element>> &out,
                  std::string &error) {
  if (!node.is_object()) {
    error = "key 'slots' must be a mapping of slot names to element lists";
    return false;
  }
  for (const std::pair<std::string, glz::generic> &entry :
       node.get<glz::generic::object_t>()) {
    if (reservedSlotNames().contains(entry.first)) {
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
  if (!requireString(object, "snippet", "element requires string key 'snippet'",
                     out.snippet, error)) {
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
        // checking can see the reference is provided; #each/#when already
        // render nothing for an empty list.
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
      if (!validateRelativePath(fromPath, "element 'from' path", error)) {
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

/// @brief Converts a YAML nav entry into a NavLink.
/// @param node YAML node expected to be a mapping.
/// @param out NavLink to fill in.
/// @param error Set to a description of the problem on failure.
/// @return true on success, false on failure.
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

/// @brief Converts a YAML page mapping into a Page.
/// @param node YAML node expected to be a mapping.
/// @param out Page to fill in.
/// @param error Set to a description of the problem on failure.
/// @return true on success, false on failure.
bool convertPage(const glz::generic &node, Page &out, std::string &error) {

  if (!node.is_object()) {
    error = "pages must be mappings";
    return false;
  }

  const glz::generic::object_t &object = node.get<glz::generic::object_t>();

  if (!requireString(object, "path", "page requires string key 'path'",
                     out.path, error)) {
    return false;
  }

  if (!validateRelativePath(out.path, "page path", error)) {
    return false;
  }

  if (!requireString(object, "title", "page requires string key 'title'",
                     out.title, error)) {
    return false;
  }

  if (!getString(object, "date", "page key 'date' must be a string", out.date,
                 error)) {
    return false;
  }
  if (!getString(object, "description",
                 "page key 'description' must be a string", out.description,
                 error)) {
    return false;
  }

  if (!object.contains("elements") || !object.at("elements").is_array()) {
    error = "page requires list key 'elements'";
    return false;
  }

  const std::vector<glz::generic> &elements =
      object.at("elements").get<glz::generic::array_t>();

  if (elements.empty()) {
    error = "page 'elements' must not be empty";
    return false;
  }

  for (const glz::generic &element : elements) {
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

  // NOTE: Extra scalar keys become page-level template values, to copy how
  // unknown element keys behave.
  for (const std::pair<std::string, glz::generic> &entry : object) {
    const std::string &key = entry.first;
    if (key == "path" || key == "title" || key == "date" ||
        key == "description" || key == "elements" || key == "slots") {
      continue;
    }
    if (!isScalar(entry.second)) {
      error =
          "page key '" + key + "' must be a scalar (string, number, boolean)";
      return false;
    }
    out.values[key] = scalarToString(entry.second);
  }

  return true;
}

/// @brief Converts the top-level YAML mapping into a SiteConfig.
/// @param node YAML node expected to be a mapping.
/// @param out SiteConfig to fill in.
/// @param error Set to a description of the problem on failure.
/// @return true on success, false on failure.
bool convertSiteConfig(const glz::generic &node, SiteConfig &out,
                       std::string &error) {
  if (!node.is_object()) {
    error = "config must be a mapping";
    return false;
  }

  const glz::generic::object_t &object = node.get<glz::generic::object_t>();

  for (const std::pair<std::string, glz::generic> &entry : object) {
    const std::string &key = entry.first;
    if (key != "title" && key != "url" && key != "nav" && key != "pages" &&
        key != "jsonLd" && key != "openGraph" && key != "slots") {
      error = "unknown config key '" + key + "'";
      return false;
    }
  }

  if (!requireString(object, "title", "config requires string key 'title'",
                     out.title, error)) {
    return false;
  }

  if (!getString(object, "url", "config key 'url' must be a string", out.url,
                 error)) {
    return false;
  }

  if (!getBool(object, "jsonLd", "config key 'jsonLd' must be a boolean",
               out.jsonLd, error)) {
    return false;
  }

  if (!getBool(object, "openGraph", "config key 'openGraph' must be a boolean",
               out.openGraph, error)) {
    return false;
  }

  if (object.contains("nav")) {
    const glz::generic &nav = object.at("nav");
    if (!nav.is_array()) {
      error = "config key 'nav' must be a list";
      return false;
    }
    for (const glz::generic &entry : nav.get<glz::generic::array_t>()) {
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

  if (!object.contains("pages") || !object.at("pages").is_array()) {
    error = "config requires list key 'pages'";
    return false;
  }

  const std::vector<glz::generic> &pages =
      object.at("pages").get<glz::generic::array_t>();
  if (pages.empty()) {
    error = "config 'pages' must not be empty";
    return false;
  }

  for (const glz::generic &page : pages) {
    Page converted;
    if (!convertPage(page, converted, error)) {
      return false;
    }
    out.pages.push_back(std::move(converted));
  }

  return true;
}

} // namespace

/// @brief Reads and validates a YAML site config file.
/// @param path Path to the YAML file to read.
/// @return The parsed SiteConfig, or a failure reason.
std::expected<SiteConfig, BuildError> parseConfig(std::string_view path) {
  glz::generic node;
  std::string buffer;
  const glz::error_ctx error = glz::read_file_yaml(node, path, buffer);
  if (error) {
    return std::unexpected(BuildError{std::string{"failed to parse YAML: "} +
                                          glz::format_error(error, node),
                                      {},
                                      0,
                                      0,
                                      0});
  }
  SiteConfig site;
  std::string conversionError;
  if (!convertSiteConfig(node, site, conversionError)) {
    return std::unexpected(
        BuildError{"invalid config: " + conversionError, {}, 0, 0, 0});
  }
  return site;
}

} // namespace s3g
