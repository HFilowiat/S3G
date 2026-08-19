// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "renderer.hpp"
#include "escape.hpp"
#include "prose.hpp"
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
      error = "duplicate snippet name '" + name + "' in " + file.string();
      return false;
    }

    std::ifstream stream(file);
    if (!stream) {
      error = "can't open snippet '" + name + "'";
      return false;
    }

    const std::string contents(std::istreambuf_iterator<char>(stream), {});
    const std::expected<std::vector<tpl::Node>, tpl::ParseError> parsed =
        tpl::parseTemplate(contents);

    if (!parsed) {
      const auto [line, col] =
          tpl::offsetToLineCol(contents, parsed.error().byteOffset);

      error = name + ":" + std::to_string(line) + ":" + std::to_string(col) +
              ": " + parsed.error().message;

      return false;
    }

    snippets[name] = *parsed;
  }
  return true;
}

///@brief Builds a template frame for an element, including nested items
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

    if (prosePathCanonical.string().find(proseDirectoryCanonical.string()) !=
        0) {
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
/// @param writeOutput When false, only validate (still renders, but no dir
/// creation or file writes)
/// @return void on success, or the failure reason.
std::expected<void, std::string>
generateSite(const SiteConfig &site,
             const std::vector<std::filesystem::path> &htmlTemplates,
             const std::filesystem::path &outputDirectory,
             const std::filesystem::path &proseDirectory, bool writeOutput) {
  std::map<std::string, std::vector<tpl::Node>> snippets;
  std::string error;

  if (!loadSnippets(htmlTemplates, snippets, error)) {
    return std::unexpected("failed to load snippets: " + error);
  }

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
      if (!writeFile(outputDirectory / page.path, rendered, error)) {
        return std::unexpected("Failed to write " + page.path + ": " + error);
      }
    }
  }

  return {};
}

/// @brief Generates a JSON-LD WebPage structured data snippet for a page.
/// @param page Page to generate structured data for.
/// @param site Site config containing the canonical URL base.
/// @return A JSON-LD string.
std::string generateJsonLd(const Page &page, const SiteConfig &site) {
  std::string json = "<script type=\"application/ld+json\">\n";
  json += "{\n";
  json += "  \"@type\": \"WebPage\",\n";
  json += "  \"name\": \"" + jsonEscape(page.title) + "\"";
  if (!page.description.empty()) {
    json += ",\n  \"description\": \"" + jsonEscape(page.description) + "\"";
  }
  if (!site.url.empty()) {
    json += ",\n  \"url\": \"" + jsonEscape(site.url + "/" + page.path) + "\"";
  }
  if (!page.date.empty()) {
    json += ",\n  \"dateModified\": \"" + jsonEscape(page.date) + "\"";
  }
  json += "\n}\n";
  json += "</script>\n";
  return json;
}

/// @brief Generates OpenGraph meta tags for a page.
/// @param page Page to generate OpenGraph tags for.
/// @return An HTML string with og meta tags.
std::string generateOpenGraph(const Page &page) {
  std::string og;
  og += "<meta property=\"og:title\" content=\"" + htmlAttrEscape(page.title) +
        "\">\n";
  if (!page.description.empty()) {
    og += "<meta property=\"og:description\" content=\"" +
          htmlAttrEscape(page.description) + "\">\n";
  }
  og += "<meta property=\"og:type\" content=\"website\">\n";
  return og;
}
