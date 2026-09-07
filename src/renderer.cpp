// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "renderer.hpp"
#include "escape.hpp"
#include "prose.hpp"
#include "seo.hpp"
#include "template.hpp"
#include <cstddef>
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

namespace s3g {
namespace {

/// @brief Copies a YAML value map into a frame, HTML escaping every value
/// @param source Untrusted (user authored) values
/// @return A map with all values escaped
std::map<std::string, std::string>
escapeValues(const std::map<std::string, std::string> &source) {
  std::map<std::string, std::string> escaped;
  for (const auto &[key, value] : source) {
    escaped[key] = detail::escapeHtml(value);
  }
  return escaped;
}

/// @brief Builds a template frame for an element, including nested items
///@param element Element to convert
///@param out Frame to fill in
std::expected<void, BuildError>
buildElementFrame(const Element &element, tpl::Frame &out,
                  const std::filesystem::path &proseDirectory) {
  out.snippet = element.snippet;
  out.values = escapeValues(element.values);

  for (const auto &[slotName, slotElements] : element.slots) {
    for (const Element &child : slotElements) {
      tpl::Frame childFrame;
      std::expected<void, BuildError> result =
          buildElementFrame(child, childFrame, proseDirectory);
      if (!result) {
        return result;
      }
      out.slots[slotName].push_back(std::move(childFrame));
    }
  }

  if (element.lists) {
    for (const auto &[listName, entries] : *element.lists) {
      auto &outList = out.lists[listName];
      for (const ListEntry &entry : entries) {
        tpl::Frame itemFrame;
        itemFrame.values = escapeValues(entry.data);
        if (!entry.name.empty()) {
          itemFrame.values["name"] = detail::escapeHtml(entry.name);
        }
        outList.push_back(std::move(itemFrame));
      }
    }
  }

  if (element.from) {
    const std::filesystem::path prosePath = proseDirectory / *element.from;
    const std::filesystem::path prosePathCanonical =
        std::filesystem::weakly_canonical(prosePath);
    const std::filesystem::path proseDirectoryCanonical =
        std::filesystem::weakly_canonical(proseDirectory);

    const std::string proseDirStr = proseDirectoryCanonical.generic_string();
    const std::string prosePathStr = prosePathCanonical.generic_string();
    if (!prosePathStr.starts_with(proseDirStr) ||
        (prosePathStr.size() > proseDirStr.size() &&
         prosePathStr[proseDirStr.size()] !=
             '/')) { // generic_string guarantees / even on Windows
      return std::unexpected(BuildError{"prose path '" + *element.from +
                                            "' escapes --prose directory",
                                        {},
                                        0,
                                        0,
                                        0});
    }

    const std::expected<prose::Node, BuildError> parsed =
        prose::parseFile(prosePath);
    if (!parsed) {
      return std::unexpected(
          wrapError(parsed, "failed to parse '" + *element.from + "'"));
    }
    out.values["prose"] = prose::renderHtml(*parsed);
  }

  return {};
}

/// @brief Writes a rendered page to file system atomically, creating parent
/// directories. Content lands in a sibling temporary file that is renamed
/// over the destination, so interrupted builds never leave truncated output.
///@param path Destination path
///@param content File contents
///@return void on success, or the failure reason
std::expected<void, BuildError> writeFile(const std::filesystem::path &path,
                                          const std::string &content) {
  const std::filesystem::path parent = path.parent_path();

  if (!parent.empty()) {
    std::error_code ec;
    std::filesystem::create_directories(parent, ec);
    if (ec) {
      return std::unexpected(BuildError{"can't create directory for " +
                                            path.string() + ": " + ec.message(),
                                        {},
                                        0,
                                        0,
                                        0});
    }
  }

  const std::filesystem::path tempPath = path.string() + ".tmp";
  {
    std::ofstream stream(tempPath);
    if (!stream) {
      return std::unexpected(BuildError{
          "can't open " + tempPath.string() + " for writing", {}, 0, 0, 0});
    }

    stream << content;
    if (!stream) {
      return std::unexpected(
          BuildError{"failed writing " + tempPath.string(), {}, 0, 0, 0});
    }
  }

  std::error_code ec;

// WARNING: This block is untested
#ifdef _WIN32
  // std::filesystem::rename on MSVC doesn't overwrite, so a rebuild fails
  // unless the stale page is removed first.
  if (std::filesystem::exists(path, ec) && !ec) {
    if (!std::filesystem::remove(path, ec)) {
      std::error_code removeEc;
      std::filesystem::remove(tempPath, removeEc);
      return std::unexpected(BuildError{"can't replace existing page at " +
                                            path.string() + ": " + ec.message(),
                                        {},
                                        0,
                                        0,
                                        0});
    }
  }
#endif // _WIN32

  std::filesystem::rename(tempPath, path, ec);
  if (ec) {
    std::error_code removeEc;
    std::filesystem::remove(tempPath, removeEc);
    return std::unexpected(BuildError{"can't put rendered page in place at " +
                                          path.string() + ": " + ec.message(),
                                      {},
                                      0,
                                      0,
                                      0});
  }

  return {};
}

constexpr size_t kMaxSerializedValueLength = 64;

/// @brief Builds frames for a slot's elements and appends them under
/// slotName. Clears any previous content of that slot first, so later
/// callers overwrite same-named slots.
/// @param slotName Slot receiving the built frames.
/// @param elements Elements to convert.
/// @param proseDirectory Directory prose files are resolved against.
/// @param errorPrefix Text starting every failure message.
/// @param out Frame owning the slot.
/// @return void on success, or the failure reason.
std::expected<void, BuildError>
appendSlotElements(const std::string &slotName,
                   const std::vector<Element> &elements,
                   const std::filesystem::path &proseDirectory,
                   const std::string &errorPrefix, tpl::Frame &out) {
  std::vector<tpl::Frame> &frames = out.slots[slotName];
  frames.clear();
  for (const Element &child : elements) {
    tpl::Frame childFrame;
    std::expected<void, BuildError> result =
        buildElementFrame(child, childFrame, proseDirectory);
    if (!result) {
      return std::unexpected(
          wrapError(result, errorPrefix + " '" + slotName + "'"));
    }
    frames.push_back(std::move(childFrame));
  }
  return {};
}

/// @brief Shortens long values so serialized trees stay readable.
/// @param value Raw frame value.
/// @return The value, truncated with an ellipsis marker when oversized.
std::string truncateSerializedValue(const std::string &value) {
  if (value.size() <= kMaxSerializedValueLength) {
    return value;
  }
  return value.substr(0, kMaxSerializedValueLength) + "...";
}

/// @brief Appends one frame subtree to a serialization buffer.
/// @param frame Frame to serialize.
/// @param header Label printed above the frame.
/// @param depth Nesting depth controlling indentation.
/// @param out Buffer appended to.
void serializeFrame(const tpl::Frame &frame, const std::string &header,
                    size_t depth, std::string &out) {
  out.append(depth * 2, ' ');
  out += header;
  out += '\n';

  const std::string valueIndent((depth + 1) * 2, ' ');
  for (const auto &[key, value] : frame.values) {
    out +=
        valueIndent + key + " = \"" + truncateSerializedValue(value) + "\"\n";
  }

  for (const auto &[slotName, frames] : frame.slots) {
    for (const tpl::Frame &item : frames) {
      serializeFrame(item, "slot(" + slotName + ")", depth + 1, out);
    }
  }

  for (const auto &[listName, items] : frame.lists) {
    size_t index = 0;
    for (const tpl::Frame &item : items) {
      serializeFrame(item, listName + "[" + std::to_string(index++) + "]",
                     depth + 1, out);
    }
  }
}

} // namespace

/// @brief Reads and compiles snippet templates keyed by filename stem.
/// @param htmlTemplates Full paths to the .html snippet templates.
/// @return The snippet set, or the failure reason.
std::expected<SnippetSet, BuildError>
loadSnippets(const std::vector<std::filesystem::path> &htmlTemplates) {
  SnippetSet set;
  for (const std::filesystem::path &file : htmlTemplates) {
    const std::string name = file.stem().string();

    if (set.nodes.contains(name)) {
      return std::unexpected(BuildError{"duplicate snippet name '" + name +
                                            "' in " + file.string(),
                                        {},
                                        0,
                                        0,
                                        0});
    }

    std::ifstream stream(file);
    if (!stream) {
      return std::unexpected(
          BuildError{"can't open snippet '" + name + "'", {}, 0, 0, 0});
    }

    std::string contents(std::istreambuf_iterator<char>(stream), {});
    const std::expected<std::vector<tpl::Node>, BuildError> parsed =
        tpl::parseTemplate(contents);

    if (!parsed) {
      const auto [line, col] =
          tpl::offsetToLineCol(contents, parsed.error().byteOffset);

      return std::unexpected(
          setPosition(BuildError{name + ": " + parsed.error().formatted(),
                                 {},
                                 parsed.error().byteOffset,
                                 0,
                                 0},
                      line, col));
    }

    set.sources[name] = std::move(contents);
    set.nodes[name] = std::move(*parsed);
  }
  return set;
}

/// @brief Builds navbar and per-page frames without rendering or writing.
/// @param site Parsed site config.
/// @param proseDirectory Directory prose files are resolved against.
/// @return Frames on success, or the failure reason.
std::expected<SiteFrames, BuildError>
buildSiteFrames(const SiteConfig &site,
                const std::filesystem::path &proseDirectory) {
  SiteFrames frames;

  frames.navbar.snippet = "navbar";
  for (const NavLink &link : site.nav) {
    tpl::Frame linkFrame;
    linkFrame.snippet = "link";
    linkFrame.values["href"] = detail::escapeHtml(link.href);
    linkFrame.values["text"] = detail::escapeHtml(link.text);
    frames.navbar.slots["navLinks"].push_back(std::move(linkFrame));
  }

  for (const Page &page : site.pages) {
    tpl::Frame pageFrame;
    pageFrame.snippet = "page";
    // Page-provided custom fields enter the scope chain first; the
    // generator-injected values below overwrite same-named fields when they
    // produce their own version, so siteTitle always wins and jsonLd/
    // openGraph win only while their features are enabled.
    pageFrame.values = escapeValues(page.values);
    pageFrame.values["siteTitle"] = detail::escapeHtml(site.title);
    pageFrame.values["title"] = detail::escapeHtml(page.title);
    pageFrame.values["date"] = detail::escapeHtml(page.date);
    pageFrame.values["description"] = detail::escapeHtml(page.description);
    if (site.jsonLd) {
      pageFrame.values["jsonLd"] = detail::generateJsonLd(page, site);
    }
    if (site.openGraph) {
      pageFrame.values["openGraph"] = detail::generateOpenGraph(page);
    }
    // Shared slots first, page slots overwrite per name: page definitions
    // win over site-wide ones, matching value precedence rules.
    for (const auto &[slotName, slotElements] : site.slots) {
      std::expected<void, BuildError> buildResult =
          appendSlotElements(slotName, slotElements, proseDirectory,
                             "failed to build shared slot", pageFrame);
      if (!buildResult) {
        return std::unexpected(buildResult.error());
      }
    }

    for (const auto &[slotName, slotElements] : page.slots) {
      std::expected<void, BuildError> buildResult =
          appendSlotElements(slotName, slotElements, proseDirectory,
                             "failed to build page slot", pageFrame);
      if (!buildResult) {
        return std::unexpected(buildResult.error());
      }
    }

    std::expected<void, BuildError> bodyResult =
        appendSlotElements("body", page.elements, proseDirectory,
                           "failed to build element frame for", pageFrame);
    if (!bodyResult) {
      return std::unexpected(bodyResult.error());
    }
    if (!site.nav.empty()) {
      pageFrame.slots["navbar"].push_back(frames.navbar);
    }
    frames.pages.push_back(std::move(pageFrame));
  }

  return frames;
}

/// @brief Serializes frames into a deterministic debug tree.
/// @param site Parsed site config providing page paths.
/// @param frames Frames built by buildSiteFrames.
/// @return Multi-line text ending with a newline.
std::string serializeSiteFrames(const SiteConfig &site,
                                const SiteFrames &frames) {
  std::string out = "site " + site.title + "\n";
  for (size_t index = 0; index < frames.pages.size(); ++index) {
    out +=
        "page " + std::to_string(index) + " " + site.pages[index].path + "\n";
    serializeFrame(frames.pages[index], frames.pages[index].snippet, 1, out);
  }
  serializeFrame(frames.navbar, "navbar", 0, out);
  return out;
}

/// @brief Validates page paths and renders every page against an existing
/// frame tree, without touching the file system.
/// @param site Parsed site config.
/// @param snippets Snippet set compiled by loadSnippets.
/// @param frames Frame tree built by buildSiteFrames.
/// @return Pages in SiteConfig order, or the failure reason.
std::expected<std::vector<RenderedPage>, BuildError>
renderSiteFromFrames(const SiteConfig &site,
                     const std::map<std::string, std::vector<tpl::Node>> &nodes,
                     const SiteFrames &frames) {
  std::set<std::string> seenPaths;
  for (const Page &page : site.pages) {
    if (page.path.empty()) {
      return std::unexpected(BuildError{"page has an empty path", {}, 0, 0, 0});
    }
    if (seenPaths.contains(page.path)) {
      return std::unexpected(
          BuildError{"duplicate page path '" + page.path + "'", {}, 0, 0, 0});
    }
    const std::string ext =
        std::filesystem::path(page.path).extension().string();
    if (ext != ".html" && ext != ".htm") {
      return std::unexpected(BuildError{
          "page path '" + page.path + "' does not have an .html extension",
          {},
          0,
          0,
          0});
    }
    seenPaths.insert(page.path);
  }

  const std::map<std::string, std::vector<tpl::Node>>::const_iterator
      pageNodes = nodes.find("page");
  if (pageNodes == nodes.end()) {
    return std::unexpected(BuildError{"unknown snippet 'page'", {}, 0, 0, 0});
  }

  std::vector<RenderedPage> pages;
  pages.reserve(site.pages.size());
  for (size_t index = 0; index < site.pages.size(); ++index) {
    RenderedPage out;
    out.path = site.pages[index].path;

    const std::expected<void, BuildError> renderResult = tpl::renderTemplate(
        pageNodes->second, frames.pages[index], nodes, out.html);
    if (!renderResult) {
      return std::unexpected(wrapError(
          renderResult, "Failed to render page '" + out.path.string() + "'"));
    }
    pages.push_back(std::move(out));
  }
  return pages;
}

std::expected<std::vector<RenderedPage>, BuildError>
renderSite(const SiteConfig &site, const SnippetSet &snippets,
           const std::filesystem::path & /*proseDirectory*/,
           const SiteFrames &frames) {
  return renderSiteFromFrames(site, snippets.nodes, frames);
}

std::expected<std::vector<RenderedPage>, BuildError>
renderSite(const SiteConfig &site, const SnippetSet &snippets,
           const std::filesystem::path &proseDirectory) {
  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(site, proseDirectory);
  if (!frames) {
    return std::unexpected(frames.error());
  }
  return renderSiteFromFrames(site, snippets.nodes, *frames);
}

/// @brief Renders the whole site and writes it into outputDirectory, using
/// a pre-built frame tree. Validation and rendering happen first so a failed
/// build never leaves an output directory behind.
/// @param site Parsed site config.
/// @param snippets Snippet set compiled by loadSnippets.
/// @param outputDirectory Destination directory for rendered pages.
/// @param frames Frame tree built by buildSiteFrames.
/// @return void on success, or the failure reason.
std::expected<void, BuildError>
generateSite(const SiteConfig &site, const SnippetSet &snippets,
             const std::filesystem::path &outputDirectory,
             const SiteFrames &frames) {
  const std::expected<std::vector<RenderedPage>, BuildError> pages =
      renderSiteFromFrames(site, snippets.nodes, frames);
  if (!pages) {
    return std::unexpected(pages.error());
  }

  std::error_code ec;
  std::filesystem::create_directories(outputDirectory, ec);
  if (ec) {
    return std::unexpected(BuildError{"can't create output directory " +
                                          outputDirectory.string() + ": " +
                                          ec.message(),
                                      {},
                                      0,
                                      0,
                                      0});
  }

  for (const RenderedPage &page : *pages) {
    const std::expected<void, BuildError> writeResult =
        writeFile(outputDirectory / page.path, page.html);
    if (!writeResult) {
      return std::unexpected(
          wrapError(writeResult, "Failed to write " + page.path.string()));
    }
  }

  return {};
}

std::expected<void, BuildError>
generateSite(const SiteConfig &site, const SnippetSet &snippets,
             const std::filesystem::path &outputDirectory,
             const std::filesystem::path &proseDirectory) {
  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(site, proseDirectory);
  if (!frames) {
    return std::unexpected(frames.error());
  }
  return generateSite(site, snippets, outputDirectory, *frames);
}

} // namespace s3g
