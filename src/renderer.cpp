// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Fifrok
#include "renderer.hpp"
#include "yaml.hpp"
#include <cstddef>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <print>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

/// @brief Loads snippet contents keyed by filename stem.
/// @param htmlTemplates Full paths to the .html templates.
/// @param snippets Snippet map to fill in.
/// @param error Set to a description of the problem on fail.
/// @return true on success, false on fail.
bool loadSnippets(const std::vector<std::filesystem::path> &htmlTemplates,
                  std::map<std::string, std::string> &snippets,
                  std::string &error) {
  for (const std::filesystem::path &file : htmlTemplates) {
    const std::string name = file.stem().string();
    if (snippets.contains(name)) {
      error = "duplicate snippet name '" + name + "'";
      return false;
    }
    std::ifstream stream(file);
    if (!stream) {
      error = "can't open snippet '" + name + "'";
      return false;
    }
    snippets[name] = std::string(std::istreambuf_iterator<char>(stream), {});
  }
  return true;
}

/// @brief Replaces every occurrence of a substring with a different substring.
/// @param text String/text to modify
/// @param stringToReplace Substring of the text that will be replaced
/// @param stringToFill Replacing string
/// @return The modified string
std::string replaceAll(std::string text, std::string_view stringToReplace,
                       std::string_view stringToFill) {
  // NOTE: Could be usefull to have an in-place version of this function
  if (stringToReplace.empty()) { // Guard to prevent infinite loop
    return text;
  }
  for (size_t position = text.find(stringToReplace);
       position != std::string::npos;
       position = text.find(stringToReplace, position + stringToFill.size())) {
    text.replace(position, stringToReplace.size(), stringToFill);
  }
  return text;
}

/// @brief Removes every remaining {{Placeholder}} token.
/// @param text Text to clean up
/// NOTE: Values are inserted raw, no html escaping; any token left after
/// substitution is dropped, a value containing a "{{***}}" would be a problem.
void stripPlaceholders(std::string &text) {
  std::string result;
  result.reserve(text.size());
  size_t position = 0;
  while (position < text.size()) {
    const size_t open = text.find("{{", position);
    if (open == std::string::npos) {
      result.append(text, position, std::string::npos);
      break;
    }
    result.append(text, position, open - position);
    const size_t close = text.find("}}", open + 2);
    if (close == std::string::npos) {
      result.append(text, open, std::string::npos);
      break;
    }
    position = close + 2;
  }
  text = std::move(result);
}
/// @brief Renders one element into its snippet, filling values and items.
/// @param element Element to render.
/// @param snippets Loaded snippets keyed by name.
/// @param out Rendered HTML appended here.
/// @param error Set to a description of the problem on failure.
/// @return true on success, false on failure.
/// @note Values are substituted raw; unprovided placeholders collapse to
///       empty (e.g. an unset image leaves an empty <img> tag).
bool renderElement(const Element &element,
                   const std::map<std::string, std::string> &snippets,
                   std::string &out, std::string &error) {
  if (!snippets.contains(element.snippet)) {
    error = "unknown snippet '" + element.snippet + "'";
    return false;
  }
  std::string content = snippets.at(element.snippet);
  for (const std::pair<const std::string, std::string> &entry :
       element.values) {
    content =
        replaceAll(std::move(content), "{{" + entry.first + "}}", entry.second);
  }
  std::string items;
  if (element.items) {
    for (const Element &child : *element.items) {
      if (!renderElement(child, snippets, items, error)) {
        return false;
      }
    }
  }
  content = replaceAll(std::move(content), "{{items}}", items);
  stripPlaceholders(content);
  out += content;
  return true;
}

/// @brief Renders a list of elements, one after another.
/// @param elements Elements to render.
/// @param snippets Loaded snippets keyed by name.
/// @param out Rendered HTML appended here.
/// @param error Set to a description of the problem on failure.
/// @return true on success, false on failure.
bool renderElements(const std::vector<Element> &elements,
                    const std::map<std::string, std::string> &snippets,
                    std::string &out, std::string &error) {
  for (const Element &element : elements) {
    if (!renderElement(element, snippets, out, error)) {
      return false;
    }
  }
  return true;
}

/// @brief Renders the site navigation into the navbar snippet.
/// @param nav Navigation entries from the site config.
/// @param snippets Loaded snippets keyed by name.
/// @param out Rendered HTML appended here.
/// @param error Set to a description of the problem on failure.
/// @return true on success, false on failure.
bool renderNavbar(const std::vector<NavLink> &nav,
                  const std::map<std::string, std::string> &snippets,
                  std::string &out, std::string &error) {
  if (!snippets.contains("link")) {
    error = "unknown snippet 'link'";
    return false;
  }
  const std::string &linkSnippet = snippets.at("link");
  std::string items;
  for (const NavLink &entry : nav) {
    std::string link = linkSnippet;
    link = replaceAll(std::move(link), "{{href}}", entry.href);
    link = replaceAll(std::move(link), "{{text}}", entry.text);
    stripPlaceholders(link);
    items += link;
  }
  if (!snippets.contains("navbar")) {
    error = "unknown snippet 'navbar'";
    return false;
  }
  std::string navbar = snippets.at("navbar");
  navbar = replaceAll(std::move(navbar), "{{items}}", items);
  stripPlaceholders(navbar);
  out += navbar;
  return true;
}

/// @brief Renders one page using the "page" wrapper snippet.
/// @param page Page to render.
/// @param site Site config (for the title prefix and navigation).
/// @param snippets Loaded snippets keyed by name.
/// @param out Rendered HTML appended here.
/// @param error Set to a description of the problem on failure.
/// @return true on success, false on failure.
bool renderPage(const Page &page, const SiteConfig &site,
                const std::map<std::string, std::string> &snippets,
                std::string &out, std::string &error) {
  if (!snippets.contains("page")) {
    error = "unknown snippet 'page'";
    return false;
  }
  std::string content = snippets.at("page");
  content = replaceAll(std::move(content), "{{siteTitle}}", site.title);
  content = replaceAll(std::move(content), "{{title}}", page.title);
  std::string navbar;
  if (!renderNavbar(site.nav, snippets, navbar, error)) {
    return false;
  }
  content = replaceAll(std::move(content), "{{navbar}}", navbar);
  std::string items;
  if (!renderElements(page.elements, snippets, items, error)) {
    return false;
  }
  content = replaceAll(std::move(content), "{{items}}", items);
  stripPlaceholders(content);
  out += content;
  return true;
}

/// @brief Writes a rendered page to disk, creating parent directories.
/// @param path Destination path.
/// @param content File contents.
/// @param error Set to a description of the problem on failure.
/// @return true on success, false on failure.
bool writeFile(const std::filesystem::path &path, const std::string &content,
               std::string &error) {
  const std::filesystem::path parent = path.parent_path();
  if (!parent.empty()) {
    std::error_code ec;
    std::filesystem::create_directories(parent, ec);
    if (ec) {
      error =
          "can't create directory for " + path.string() + ": " + ec.message();
      return false;
    }
  }
  std::ofstream stream(path);
  if (!stream) {
    error = "can't open " + path.string() + " for writing";
    return false;
  }
  stream << content;
  if (!stream) {
    error = "failed writing " + path.string();
    return false;
  }
  return true;
}

} // namespace

/// @brief Renders the whole site from the parsed config and snippets.
/// @param site Parsed site config.
/// @param htmlTemplates Full paths to the .html snippet templates.
/// @param outputDirectory Directory the rendered pages are written to.
/// @return true on success, false on failure (the reason is printed).
std::expected<void, std::string>
generateSite(const SiteConfig &site,
             const std::vector<std::filesystem::path> &htmlTemplates,
             const std::filesystem::path &outputDirectory) {
  std::map<std::string, std::string> snippets;
  std::string error;

  if (!loadSnippets(htmlTemplates, snippets, error)) {
    return std::unexpected("failed to load snippets: " + error);
  }

  std::error_code ec;
  std::filesystem::create_directories(outputDirectory, ec);
  if (ec) {
    return std::unexpected("can't create output direcotry " +
                           outputDirectory.string() + ": " + ec.message());
  }

  std::set<std::string> seenPaths;
  for (const Page &page : site.pages) {
    if (page.path.empty()) {
      return std::unexpected("page has an empty path");
    }
    if (seenPaths.contains(page.path)) {
      return std::unexpected("duplicate page path '" + page.path + "'");
    }
    seenPaths.insert(page.path);
  }

  for (const Page &page : site.pages) {
    std::string rendered;
    if (!renderPage(page, site, snippets, rendered, error)) {
      return std::unexpected("Failed to render page" + page.path + ": " +
                             error);
    }
    if (!writeFile(outputDirectory / page.path, rendered, error)) {
      std::println(stderr, "Failed to write {}: {}", page.path, error);
      return std::unexpected("Failed to write " + page.path + ": " + error);
    }
  }

  std::println("Rendered {} pages", site.pages.size());
  return {}; // NOTE: I'm not sure if this is the right way to handle the void
             // return
}

///@brief Copies the static assets directory directly into the output directory
///@param sourceDirectory Dir to copy from
///@param outputDirectory Dir to copy to (created by generateSite)
///@return true on success or when the source is absent, false on error;
std::expected<void, std::string>
copyStatic(const std::filesystem::path &sourceDirectory,
           const std::filesystem::path &outputDirectory) {
  std::error_code ec;
  if (!std::filesystem::exists(sourceDirectory, ec)) {
    return std::unexpected("can't create output directory " +
                           outputDirectory.string() + ": " + ec.message());
  }
  if (ec) {
    return std::unexpected("error while checking static directory" +
                           sourceDirectory.string() + ": " + ec.message());
  }
  const std::filesystem::copy_options options =
      std::filesystem::copy_options::recursive |
      std::filesystem::copy_options::overwrite_existing;
  std::filesystem::copy(sourceDirectory, outputDirectory, options, ec);
  if (ec) {
    return std::unexpected("failed to copy static files from " +
                           sourceDirectory.string() + ": " + ec.message());
  }
  return {};
}
