// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Fifrok
#include "renderer.hpp"
#include "site.hpp"
#include "template.hpp"
#include <expected>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {

/// @brief Reads and compiles snippet templates keyed by filename
/// @param htmlTemplates Full paths to the .html templates.
/// @param snippets Compiled snippets to fill in
/// @param error Set to a description of the problem on fail.
/// @return true on success, false on fail.
bool loadSnippets(const std::vector<std::filesystem::path> &htmlTemplates,
                  std::map<std::string, std::vector<tpl::Node>> &snippets,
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

    const std::string contents(std::istreambuf_iterator<char>(stream), {});
    const std::expected<std::vector<tpl::Node>, std::string> parsed =
        tpl::parseTemplate(contents);

    if (!parsed) {
      error = "failed to parse template '" + name + "': " + parsed.error();
      return false;
    }

    snippets[name] = *parsed;
  }
  return true;
}

///@brief Builds a template frame for an element, including nested items
///@param element Element to convert
///@param out Frame to fill in
void buildElementFrame(const Element &element, tpl::Frame &out) {
  out.snippet = element.snippet;
  out.values = element.values;
  if (element.items) {
    for (const Element &child : *element.items) {
      tpl::Frame childFrame;
      buildElementFrame(child, childFrame);
      out.children.push_back(std::move(childFrame));
    }
  }
  if (element.lists) {
    for (const auto &[listName, entries] : *element.lists) {
      for (const ListEntry &entry : entries) {
        tpl::Frame itemFrame;
        itemFrame.values = entry.data;
        if (!entry.name.empty()) {
          itemFrame.values["name"] = entry.name;
        }
        out.lists[listName].push_back(std::move(itemFrame));
      }
    }
  }
}

///@brief Writes a rendered page to file system, creating parent directories
///@param path Destination path
///@param content File contents
///@param error Set to a description of the problem on fail
///@return true on success, false on failure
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
/// @return void on success, or the failure reason.
std::expected<void, std::string>
generateSite(const SiteConfig &site,
             const std::vector<std::filesystem::path> &htmlTemplates,
             const std::filesystem::path &outputDirectory) {
  std::map<std::string, std::vector<tpl::Node>> snippets;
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
    tpl::Frame navbarFrame;
    navbarFrame.snippet = "navbar";

    for (const NavLink &link : site.nav) {
      tpl::Frame linkFrame;
      linkFrame.snippet = "link";
      linkFrame.values["href"] = link.href;
      linkFrame.values["text"] = link.text;
      navbarFrame.children.push_back(std::move(linkFrame));
    }

    tpl::Frame pageFrame;
    pageFrame.snippet = "page";
    pageFrame.values["siteTitle"] = site.title;
    pageFrame.values["title"] = page.title;
    for (const Element &element : page.elements) {
      tpl::Frame elementFrame;
      buildElementFrame(element, elementFrame);
      pageFrame.children.push_back(std::move(elementFrame));
    }

    const std::map<std::string, std::vector<tpl::Node>>::const_iterator
        pageNodes = snippets.find("page");
    if (pageNodes == snippets.end()) {
      return std::unexpected("unknown snippet 'page'");
    }

    std::string rendered;
    const std::expected<void, std::string> renderResult = tpl::renderTemplate(
        pageNodes->second, pageFrame, snippets, &navbarFrame, rendered);

    if (!renderResult) {
      return std::unexpected("Failed to render page" + page.path + ": " +
                             renderResult.error());
    }

    if (!writeFile(outputDirectory / page.path, rendered, error)) {
      return std::unexpected("Failed to write " + page.path + ": " + error);
    }
  }

  return {};
}
