// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "renderer.hpp"
#include "escape.hpp"
#include "prose.hpp"
#include "seo.hpp"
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
/// @return Compiled snippets, or the failure reason.
std::expected<std::map<std::string, std::vector<tpl::Node>>, std::string>
loadSnippets(const std::vector<std::filesystem::path> &htmlTemplates) {
  std::map<std::string, std::vector<tpl::Node>> snippets;
  for (const std::filesystem::path &file : htmlTemplates) {
    const std::string name = file.stem().string();

    if (snippets.contains(name)) {
      return std::unexpected("duplicate snippet name '" + name + "' in " +
                             file.string());
    }

    std::ifstream stream(file);
    if (!stream) {
      return std::unexpected("can't open snippet '" + name + "'");
    }

    const std::string contents(std::istreambuf_iterator<char>(stream), {});
    const std::expected<std::vector<tpl::Node>, tpl::ParseError> parsed =
        tpl::parseTemplate(contents);

    if (!parsed) {
      const auto [line, col] =
          tpl::offsetToLineCol(contents, parsed.error().byteOffset);

      return std::unexpected(name + ":" + std::to_string(line) + ":" +
                             std::to_string(col) + ": " +
                             parsed.error().message);
    }

    snippets[name] = *parsed;
  }
  return snippets;
}

/// @brief Builds a template frame for an element, including nested items
///@param element Element to convert
///@param out Frame to fill in
std::expected<void, std::string>
buildElementFrame(const Element &element, tpl::Frame &out,
                  const std::filesystem::path &proseDirectory) {
  out.snippet = element.snippet;
  out.values = element.values;

  if (element.items) {
    for (const Element &child : *element.items) {
      tpl::Frame childFrame;
      std::expected<void, std::string> result =
          buildElementFrame(child, childFrame, proseDirectory);
      if (!result) {
        return result;
      }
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

  if (element.from) {
    const std::filesystem::path prosePath = proseDirectory / *element.from;
    const std::filesystem::path prosePathCanonical =
        std::filesystem::weakly_canonical(prosePath);
    const std::filesystem::path proseDirectoryCanonical =
        std::filesystem::weakly_canonical(proseDirectory);

    const std::string proseDirStr = proseDirectoryCanonical.string();
    const std::string prosePathStr = prosePathCanonical.string();
    if (!prosePathStr.starts_with(proseDirStr) ||
        (prosePathStr.size() > proseDirStr.size() &&
         prosePathStr[proseDirStr.size()] != '/')) {
      return std::unexpected("prose path '" + *element.from +
                             "' escapes --prose directory");
    }

    const std::expected<prose::Node, std::string> parsed =
        prose::parseFile(prosePath);
    if (!parsed) {
      return std::unexpected("failed to parse '" + *element.from +
                             "': " + parsed.error());
    }
    out.values["prose"] = prose::renderHtml(*parsed);
  }

  return {};
}

/// @brief Writes a rendered page to file system, creating parent directories
///@param path Destination path
///@param content File contents
///@return void on success, or the failure reason
std::expected<void, std::string>
writeFile(const std::filesystem::path &path, const std::string &content) {
  const std::filesystem::path parent = path.parent_path();

  if (!parent.empty()) {
    std::error_code ec;
    std::filesystem::create_directories(parent, ec);
    if (ec) {
      return std::unexpected("can't create directory for " + path.string() +
                             ": " + ec.message());
    }
  }

  std::ofstream stream(path);
  if (!stream) {
    return std::unexpected("can't open " + path.string() + " for writing");
  }

  stream << content;
  if (!stream) {
    return std::unexpected("failed writing " + path.string());
  }

  return {};
}

} // namespace

/// @brief Renders the whole site from the parsed config and snippets.
/// @param site Parsed site config.
/// @param htmlTemplates Full paths to the .html snippet templates.
/// @param outputDirectory Directory the rendered pages are written to.
/// @param writeOutput When false, only validate (still renders, but no dir
/// creation or file writes)
/// @return void on success, or the failure reason.
std::expected<void, std::string>
generateSite(const SiteConfig &site,
             const std::vector<std::filesystem::path> &htmlTemplates,
             const std::filesystem::path &outputDirectory,
             const std::filesystem::path &proseDirectory, bool writeOutput) {
  std::expected<std::map<std::string, std::vector<tpl::Node>>, std::string>
      snippetsResult = loadSnippets(htmlTemplates);
  if (!snippetsResult) {
    return std::unexpected("failed to load snippets: " +
                           snippetsResult.error());
  }
  std::map<std::string, std::vector<tpl::Node>> snippets =
      std::move(*snippetsResult);

  if (writeOutput) {
    std::error_code ec;
    std::filesystem::create_directories(outputDirectory, ec);
    if (ec) {
      return std::unexpected("can't create output directory " +
                             outputDirectory.string() + ": " + ec.message());
    }
  }

  std::set<std::string> seenPaths;
  for (const Page &page : site.pages) {
    if (page.path.empty()) {
      return std::unexpected("page has an empty path");
    }
    if (seenPaths.contains(page.path)) {
      return std::unexpected("duplicate page path '" + page.path + "'");
    }
    const std::string ext = std::filesystem::path(page.path).extension().string();
    if (ext != ".html" && ext != ".htm") {
      return std::unexpected("page path '" + page.path +
                             "' does not have an .html extension");
    }
    seenPaths.insert(page.path);
  }

  tpl::Frame navbarFrame;
  navbarFrame.snippet = "navbar";
  for (const NavLink &link : site.nav) {
    tpl::Frame linkFrame;
    linkFrame.snippet = "link";
    linkFrame.values["href"] = link.href;
    linkFrame.values["text"] = link.text;
    navbarFrame.children.push_back(std::move(linkFrame));
  }

  for (const Page &page : site.pages) {
    tpl::Frame pageFrame;
    pageFrame.snippet = "page";
    pageFrame.values["siteTitle"] = site.title;
    pageFrame.values["title"] = page.title;
    if (site.jsonLd) {
      pageFrame.values["jsonLd"] = generateJsonLd(page, site);
    }
    if (site.openGraph) {
      pageFrame.values["openGraph"] = generateOpenGraph(page);
    }
    for (const Element &element : page.elements) {
      tpl::Frame elementFrame;

      auto buildResult =
          buildElementFrame(element, elementFrame, proseDirectory);

      if (!buildResult) {
        return std::unexpected("failed to build element frame: " +
                               buildResult.error());
      }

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
      return std::unexpected("Failed to render page '" + page.path +
                             "': " + renderResult.error());
    }

    if (writeOutput) {
      const std::expected<void, std::string> writeResult =
          writeFile(outputDirectory / page.path, rendered);
      if (!writeResult) {
        return std::unexpected("Failed to write " + page.path + ": " +
                               writeResult.error());
      }
    }
  }

  return {};
}
