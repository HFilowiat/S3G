// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "render/renderer.hpp"
#include "config/content.hpp"
#include "config/graph.hpp"
#include "core/escape.hpp"
#include "core/filesystem.hpp"
#include "prose/prose.hpp"
#include "render/seo.hpp"
#include "render/template.hpp"
#include <algorithm>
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

struct TemplateUsage {
  std::set<std::string, std::less<>> values;
  std::set<std::string, std::less<>> lists;
  std::set<std::string, std::less<>> slots;

  void merge(const TemplateUsage &other) {
    values.insert(other.values.begin(), other.values.end());
    lists.insert(other.lists.begin(), other.lists.end());
    slots.insert(other.slots.begin(), other.slots.end());
  }
};

struct UsageFilter {
  const TemplateUsage *usage{nullptr};

  [[nodiscard]] bool value(std::string_view name) const {
    return usage == nullptr || usage->values.contains(name);
  }

  [[nodiscard]] bool list(std::string_view name) const {
    return usage == nullptr || usage->lists.contains(name);
  }

  [[nodiscard]] bool slot(std::string_view name) const {
    return usage == nullptr || usage->slots.contains(name);
  }
};

tpl::ValueMap escapeValues(const std::map<std::string, std::string> &source) {
  tpl::ValueMap escaped;
  for (const auto &[key, value] : source) {
    escaped[key] = detail::escapeHtml(value);
  }
  return escaped;
}

tpl::ValueMap escapeValues(const std::map<std::string, std::string> &source,
                           const UsageFilter &filter) {
  tpl::ValueMap escaped;
  for (const auto &[key, value] : source) {
    if (filter.value(key)) {
      escaped[key] = detail::escapeHtml(value);
    }
  }
  return escaped;
}

void setEscaped(tpl::ValueMap &values, std::string_view name,
                std::string_view value) {
  values.insert_or_assign(std::string{name}, detail::escapeHtml(value));
}

void setRelativeUrl(tpl::ValueMap &values, std::string_view name,
                    std::string_view fromPage, std::string_view target) {
  setEscaped(values, name, relativeUrl(fromPage, target));
}

void setEscapedIfUsed(tpl::ValueMap &values, std::string_view name,
                      std::string_view value, const UsageFilter &filter) {
  if (filter.value(name)) {
    setEscaped(values, name, value);
  }
}

void setRelativeUrlIfUsed(tpl::ValueMap &values, std::string_view name,
                          std::string_view fromPage, std::string_view target,
                          const UsageFilter &filter) {
  if (filter.value(name)) {
    setRelativeUrl(values, name, fromPage, target);
  }
}

struct ProseContext {
  ProseContext(const std::filesystem::path &directory, prose::Cache &cache)
      : directory{directory}, cache{cache},
        rootText{std::filesystem::weakly_canonical(directory).generic_string()},
        rootPrefix{rootText + "/"} {}

  const std::filesystem::path &directory;
  prose::Cache &cache;
  std::string rootText;
  std::string rootPrefix;
};

std::expected<void, BuildError>
buildElementFrame(const Element &element, tpl::Frame &out,
                  const ProseContext &prose) {
  out.snippet = element.snippet;
  out.values = escapeValues(element.values);

  for (const auto &[slotName, slotElements] : element.slots) {
    for (const Element &child : slotElements) {
      tpl::Frame childFrame;
      std::expected<void, BuildError> result =
          buildElementFrame(child, childFrame, prose);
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
          setEscaped(itemFrame.values, "name", entry.name);
        }
        outList.push_back(std::move(itemFrame));
      }
    }
  }

  if (element.from) {
    const std::filesystem::path prosePath = prose.directory / *element.from;
    const std::string pathText =
        std::filesystem::weakly_canonical(prosePath).generic_string();
    const bool staysInside = pathText == prose.rootText ||
                             pathText.starts_with(prose.rootPrefix);
    if (!staysInside) {
      return std::unexpected(BuildError{"prose path '" + *element.from +
                                        "' escapes --prose directory"});
    }

    const std::expected<std::string, BuildError> &rendered =
        prose.cache.render(prosePath);
    if (!rendered) {
      return std::unexpected(
          wrapError(rendered, "failed to parse '" + *element.from + "'"));
    }
    out.values["prose"] = *rendered;
  }

  return {};
}

std::expected<std::vector<tpl::Frame>, BuildError>
buildSlotFrames(const std::vector<Element> &elements,
                const ProseContext &prose, std::string_view errorPrefix) {
  std::vector<tpl::Frame> frames;
  frames.reserve(elements.size());
  for (const Element &child : elements) {
    tpl::Frame childFrame;
    std::expected<void, BuildError> result =
        buildElementFrame(child, childFrame, prose);
    if (!result) {
      return std::unexpected(wrapError(result, std::string{errorPrefix}));
    }
    frames.push_back(std::move(childFrame));
  }
  return frames;
}

std::expected<void, BuildError>
appendSlotElements(std::string_view slotName,
                   const std::vector<Element> &elements,
                   const ProseContext &prose, std::string_view errorPrefix,
                   tpl::Frame &out) {
  std::expected<std::vector<tpl::Frame>, BuildError> frames =
      buildSlotFrames(elements, prose,
                      std::string{errorPrefix} + " '" + std::string{slotName} +
                          "'");
  if (!frames) {
    return std::unexpected(frames.error());
  }
  out.slots.insert_or_assign(std::string{slotName}, std::move(*frames));
  return {};
}

std::string tagUrl(const SiteGraph &graph, std::string_view collection,
                   const Tag &tag, std::string_view fromPage) {
  const TaxonomyConfig *taxonomy = graph.taxonomyForCollection(collection);
  if (taxonomy == nullptr) {
    return "";
  }
  const std::string_view path = graph.termPath(taxonomy->name, tag.slug);
  if (path.empty()) {
    return "";
  }
  return relativeUrl(fromPage, path);
}

void appendTagFrames(const std::vector<Tag> &tags, tpl::Frame &frame,
                     const SiteGraph &graph, std::string_view collection,
                     std::string_view fromPage) {
  std::vector<tpl::Frame> &items = frame.lists["tags"];
  for (const Tag &tag : tags) {
    tpl::Frame item;
    item.snippet = "tag";
    setEscaped(item.values, "name", tag.name);
    setEscaped(item.values, "slug", tag.slug);
    setEscaped(item.values, "url", tagUrl(graph, collection, tag, fromPage));
    items.push_back(std::move(item));
  }
}

tpl::ValueMap collectionItemValues(const Page &entry,
                                   std::string_view fromPage,
                                   const SiteConfig &site) {
  tpl::ValueMap values;
  setRelativeUrl(values, "url", fromPage, entry.path);
  setEscaped(values, "path", entry.path);
  setEscaped(values, "title", entry.title);
  setEscaped(values, "slug", entry.slug);
  setEscaped(values, "collection", entry.collection);
  setEscaped(values, "date", entry.date);
  setEscaped(values, "dateIso", entry.date);
  setEscaped(values, "dateDisplay", formatDate(entry.date, site.dateFormat));
  setEscaped(values, "description", entry.description);
  setEscaped(values, "summary",
             entry.summary.empty() ? entry.description : entry.summary);
  setEscaped(values, "author",
             entry.author.empty() ? site.author : entry.author);
  return values;
}

tpl::Frame makeEntryFrame(const Page &entry, std::string_view fromPage,
                          const SiteConfig &site, const SiteGraph &graph,
                          bool includeTags) {
  tpl::Frame item;
  item.snippet = "entry";
  item.values = collectionItemValues(entry, fromPage, site);
  if (includeTags) {
    appendTagFrames(entry.tags, item, graph, entry.collection, fromPage);
  }
  return item;
}

void appendCollectionLists(const SiteConfig &site, const Page &page,
                           tpl::Frame &frame, const SiteGraph &graph,
                           const UsageFilter &filter) {
  const std::string &fromPage = page.path;
  const bool includeTags = filter.list("tags");
  for (const Collection &collection : site.collections) {
    if (!filter.list(collection.name)) {
      continue;
    }
    const std::vector<const Page *> &entries =
        graph.collectionPages(collection.name);
    size_t begin = 0;
    size_t end = entries.size();
    if (page.kind == PageKind::Pagination &&
        page.paginationCollection == collection.name &&
        collection.paginate.has_value()) {
      const size_t pageSize = collection.paginate->pageSize;
      if (pageSize > 0 && page.pageNumber > 0) {
        begin = (page.pageNumber - 1) * pageSize;
        begin = std::min(begin, entries.size());
        end = std::min(page.pageNumber * pageSize, entries.size());
        end = std::max(begin, end);
      }
    }
    std::vector<tpl::Frame> &items = frame.lists[collection.name];
    items.reserve(items.size() + (end - begin));
    for (size_t index = begin; index < end; ++index) {
      items.push_back(
          makeEntryFrame(*entries[index], fromPage, site, graph, includeTags));
    }
  }
}

void appendTaxonomyContext(const SiteConfig &site, const Page &page,
                           tpl::Frame &frame, const SiteGraph &graph,
                           const UsageFilter &filter) {
  if (page.kind != PageKind::TaxonomyTerm) {
    return;
  }
  setEscapedIfUsed(frame.values, injectedTaxonomy, page.taxonomy, filter);
  setEscapedIfUsed(frame.values, injectedTerm, page.term, filter);
  setEscapedIfUsed(frame.values, injectedTermSlug, page.termSlug, filter);
  setRelativeUrlIfUsed(frame.values, injectedTermUrl, page.path, page.path,
                       filter);

  if (!filter.list("entries")) {
    return;
  }
  const TaxonomyConfig *taxonomy = graph.taxonomy(page.taxonomy);
  if (taxonomy == nullptr) {
    return;
  }
  const bool includeTags = filter.list("tags");
  std::vector<tpl::Frame> &items = frame.lists["entries"];
  for (const Page *entry : graph.termEntries(taxonomy->name, page.termSlug)) {
    items.push_back(
        makeEntryFrame(*entry, page.path, site, graph, includeTags));
  }
}

std::string paginationPath(const PaginationConfig &config, size_t pageNumber) {
  const std::expected<std::string, BuildError> expanded =
      expandPaginationPath(config, pageNumber);
  return expanded ? *expanded : std::string{};
}

void appendPaginationContext(const Page &page, tpl::Frame &frame,
                             const SiteGraph &graph) {
  if (page.kind != PageKind::Pagination) {
    return;
  }
  frame.values["pageNumber"] = std::to_string(page.pageNumber);
  frame.values["totalPages"] = std::to_string(page.totalPages);

  const Collection *collection = graph.collection(page.paginationCollection);
  if (collection == nullptr || !collection->paginate.has_value()) {
    return;
  }
  const PaginationConfig &config = *collection->paginate;
  const std::string firstPath = page.paginationFirstPath.empty()
                                    ? config.firstPath
                                    : page.paginationFirstPath;
  std::string lastPath = firstPath;
  if (page.totalPages > 1) {
    lastPath = paginationPath(config, page.totalPages);
  }

  setRelativeUrl(frame.values, injectedFirstPageUrl, page.path, firstPath);
  if (!lastPath.empty()) {
    setRelativeUrl(frame.values, injectedLastPageUrl, page.path, lastPath);
  }
  if (page.pageNumber > 1) {
    const std::string previousPath =
        page.pageNumber == 2 ? firstPath
                             : paginationPath(config, page.pageNumber - 1);
    if (!previousPath.empty()) {
      setRelativeUrl(frame.values, injectedPrevPageUrl, page.path, previousPath);
    }
  }
  if (page.pageNumber < page.totalPages) {
    const std::string nextPath = paginationPath(config, page.pageNumber + 1);
    if (!nextPath.empty()) {
      setRelativeUrl(frame.values, injectedNextPageUrl, page.path, nextPath);
    }
  }
}

void appendPostNavigation(const SiteConfig &site, const Page &page,
                          tpl::Frame &frame, const SiteGraph &graph,
                          const UsageFilter &filter) {
  if (page.kind != PageKind::CollectionEntry) {
    return;
  }

  const PostNavigation &navigation = graph.navigation(page);
  if (navigation.previous != nullptr) {
    setRelativeUrlIfUsed(frame.values, injectedPrevPostUrl, page.path,
                         navigation.previous->path, filter);
    setEscapedIfUsed(frame.values, injectedPrevPostTitle,
                     navigation.previous->title, filter);
  }
  if (navigation.next != nullptr) {
    setRelativeUrlIfUsed(frame.values, injectedNextPostUrl, page.path,
                         navigation.next->path, filter);
    setEscapedIfUsed(frame.values, injectedNextPostTitle,
                     navigation.next->title, filter);
  }

  if (!filter.list("related")) {
    return;
  }
  const bool includeTags = filter.list("tags");
  std::vector<tpl::Frame> &items = frame.lists["related"];
  const std::vector<RelatedPage> &related = graph.related(page);
  items.reserve(related.size());
  for (const RelatedPage &entry : related) {
    tpl::Frame item =
        makeEntryFrame(*entry.page, page.path, site, graph, includeTags);
    item.values["sharedTagCount"] = std::to_string(entry.sharedTagCount);
    items.push_back(std::move(item));
  }
}

} // namespace

std::expected<SnippetSet, BuildError>
loadSnippets(const std::vector<std::filesystem::path> &htmlTemplates) {
  SnippetSet set;
  for (const std::filesystem::path &file : htmlTemplates) {
    const std::string name = file.stem().string();

    if (set.nodes.contains(name)) {
      return std::unexpected(BuildError{"duplicate snippet name '" + name +
                                        "' in " + file.string()});
    }

    std::ifstream stream(file);
    if (!stream) {
      return std::unexpected(BuildError{"can't open snippet '" + name + "'"});
    }

    std::string contents(std::istreambuf_iterator<char>(stream), {});
    std::expected<std::vector<tpl::Node>, BuildError> parsed =
        tpl::parseTemplate(contents);

    if (!parsed) {
      const auto [line, col] =
          tpl::offsetToLineCol(contents, parsed.error().byteOffset);

      return std::unexpected(
          setPosition(at(name + ": " + parsed.error().formatted(),
                         parsed.error().byteOffset),
                      line, col));
    }

    set.sources[name] = std::move(contents);
    set.nodes[name] = std::move(*parsed);
  }
  return set;
}

namespace {

std::string pageRootPrefix(std::string_view pagePath) {
  const std::filesystem::path parent =
      std::filesystem::path{std::string{pagePath}}.parent_path();
  std::string prefix;
  for (const std::filesystem::path &part : parent) {
    if (part.empty() || part == ".") {
      continue;
    }
    prefix += "../";
  }
  return prefix;
}

std::string navUrl(std::string_view href, std::string_view fromPage) {
  if (!isInternalLink(href)) {
    return std::string{href};
  }
  const size_t cut = href.find_first_of("?#");
  const std::string_view path = cut == std::string_view::npos
                                    ? href
                                    : href.substr(0, cut);
  if (path.empty()) {
    return std::string{href};
  }
  const std::string_view suffix =
      cut == std::string_view::npos ? std::string_view{} : href.substr(cut);
  return relativeUrl(fromPage, path) + std::string{suffix};
}

void injectPageValues(const SiteConfig &site, const Page &page,
                      tpl::Frame &pageFrame, const UsageFilter &filter) {
  // Page-provided custom fields enter the scope chain first. Generator-injected
  // values below overwrite same-named fields when they produce their own
  // version. siteName always wins. jsonLd and openGraph win only while their
  // features are enabled.
  pageFrame.values = escapeValues(page.values, filter);
  setEscapedIfUsed(pageFrame.values, injectedSiteName, site.title, filter);
  setEscapedIfUsed(pageFrame.values, injectedTitle, page.title, filter);
  setEscapedIfUsed(pageFrame.values, injectedDate, page.date, filter);
  setEscapedIfUsed(pageFrame.values, injectedDescription, page.description,
                   filter);
  setEscapedIfUsed(pageFrame.values, injectedLanguage, site.language, filter);
  if (filter.value(injectedSiteUrl)) {
    setEscaped(pageFrame.values, injectedSiteUrl, normalizeSiteUrl(site.url));
  }
  if (filter.value(injectedRootPrefix)) {
    setEscaped(pageFrame.values, injectedRootPrefix,
               pageRootPrefix(page.path));
  }
  if (filter.value(injectedCanonicalUrl)) {
    setEscaped(pageFrame.values, injectedCanonicalUrl,
               absoluteUrl(site.url, page.path));
  }
  // A standalone page may define its own `summary` as an extra scalar. Use the
  // description fallback only when the page doesn't provide one.
  if (filter.value(injectedSummary)) {
    if (!page.summary.empty()) {
      setEscaped(pageFrame.values, injectedSummary, page.summary);
    } else if (!page.description.empty() &&
               !pageFrame.values.contains(injectedSummary)) {
      setEscaped(pageFrame.values, injectedSummary, page.description);
    }
  }
  // Same precedence for `author`. An explicit page value wins over the site
  // fallback, and collection entries always carry page.author.
  if (filter.value(injectedAuthor)) {
    if (!page.author.empty()) {
      setEscaped(pageFrame.values, injectedAuthor, page.author);
    } else if (!site.author.empty() &&
               !pageFrame.values.contains(injectedAuthor)) {
      setEscaped(pageFrame.values, injectedAuthor, site.author);
    }
  }
  setEscapedIfUsed(pageFrame.values, injectedDateIso, page.date, filter);
  if (filter.value(injectedDateDisplay)) {
    setEscaped(pageFrame.values, injectedDateDisplay,
               formatDate(page.date, site.dateFormat));
  }
  setEscapedIfUsed(pageFrame.values, injectedPageKind,
                   pageKindName(page.kind), filter);
  if (!page.slug.empty()) {
    setEscapedIfUsed(pageFrame.values, injectedSlug, page.slug, filter);
  }
  if (!page.collection.empty()) {
    setEscapedIfUsed(pageFrame.values, injectedCollection, page.collection,
                     filter);
  }
  if (site.jsonLd && filter.value(injectedJsonLd)) {
    pageFrame.values.insert_or_assign(std::string{injectedJsonLd},
                                      detail::generateJsonLd(page, site));
  }
  if (site.openGraph && filter.value(injectedOpenGraph)) {
    pageFrame.values.insert_or_assign(std::string{injectedOpenGraph},
                                      detail::generateOpenGraph(page, site));
  }
}

tpl::FrameList makeNavigationFrames(const SiteConfig &site) {
  tpl::FrameList frames;
  frames.reserve(site.nav.size());
  for (const NavLink &link : site.nav) {
    tpl::Frame linkFrame;
    linkFrame.snippet = "link";
    setEscaped(linkFrame.values, "href", link.href);
    linkFrame.values.insert_or_assign("hrefRaw", link.href);
    setEscaped(linkFrame.values, "text", link.text);
    frames.push_back(std::move(linkFrame));
  }
  return frames;
}

std::expected<tpl::Frame, BuildError>
buildPageFrame(const SiteConfig &site, const Page &page,
               const SiteGraph &graph, const ProseContext &prose,
               const tpl::FrameList &navFrames,
               const tpl::FrameMap &sharedSlots, const UsageFilter &filter) {
  tpl::Frame pageFrame;
  pageFrame.snippet = page.layout;
  injectPageValues(site, page, pageFrame, filter);
  if (filter.list("nav")) {
    tpl::FrameList nav = navFrames;
    for (tpl::Frame &item : nav) {
      const auto raw = item.values.find("hrefRaw");
      if (raw != item.values.end()) {
        setEscaped(item.values, "url", navUrl(raw->second, page.path));
      }
    }
    pageFrame.lists.insert_or_assign("nav", std::move(nav));
  }
  // Collection lists are available on every page. The current page's own tags
  // are exposed as a `tags` list for post layouts. An empty list keeps
  // untagged posts safe for templates that iterate tags. Generated pages then
  // add their own term/pagination context and post navigation.
  appendCollectionLists(site, page, pageFrame, graph, filter);
  if (filter.list("tags")) {
    appendTagFrames(page.tags, pageFrame, graph, page.collection, page.path);
  }
  appendTaxonomyContext(site, page, pageFrame, graph, filter);
  appendPaginationContext(page, pageFrame, graph);
  appendPostNavigation(site, page, pageFrame, graph, filter);
  // Shared slots first, page slots overwrite per name. Page definitions win
  // over site-wide ones, matching value precedence rules.
  for (const auto &[slotName, slotFrames] : sharedSlots) {
    if (filter.slot(slotName)) {
      pageFrame.slots.emplace(slotName, slotFrames);
    }
  }

  for (const auto &[slotName, slotElements] : page.slots) {
    if (!filter.slot(slotName)) {
      continue;
    }
    std::expected<void, BuildError> buildResult =
        appendSlotElements(slotName, slotElements, prose,
                           "failed to build page slot", pageFrame);
    if (!buildResult) {
      return std::unexpected(buildResult.error());
    }
  }

  if (filter.slot(reservedBodySlot)) {
    std::expected<void, BuildError> bodyResult = appendSlotElements(
        reservedBodySlot, page.elements, prose,
        "failed to build element frame for", pageFrame);
    if (!bodyResult) {
      return std::unexpected(bodyResult.error());
    }
  }
  return pageFrame;
}

void collectNodeUsage(const std::vector<tpl::Node> &nodes,
                      TemplateUsage &usage) {
  for (const tpl::Node &node : nodes) {
    switch (node.kind) {
    case tpl::Node::Kind::Text:
      break;
    case tpl::Node::Kind::Value:
      usage.values.insert(node.name);
      break;
    case tpl::Node::Kind::Slot:
      usage.slots.insert(node.name);
      break;
    case tpl::Node::Kind::When:
      usage.values.insert(node.name);
      usage.lists.insert(node.name);
      break;
    case tpl::Node::Kind::Each:
      usage.lists.insert(node.name);
      break;
    }
    collectNodeUsage(node.children, usage);
    collectNodeUsage(node.elseChildren, usage);
  }
}

void collectElementUsage(
    const Element &element,
    const std::map<std::string, TemplateUsage, std::less<>> &usageBySnippet,
    TemplateUsage &usage) {
  visitElementTree(element, [&](const Element &current) {
    const auto found = usageBySnippet.find(current.snippet);
    if (found != usageBySnippet.end()) {
      usage.merge(found->second);
    }
  });
}

TemplateUsage collectPageUsage(
    const Page &page, const SiteConfig &site,
    const std::map<std::string, TemplateUsage, std::less<>> &usageBySnippet) {
  TemplateUsage usage;
  const auto layout = usageBySnippet.find(page.layout);
  if (layout != usageBySnippet.end()) {
    usage.merge(layout->second);
  }
  for (const Element &element : page.elements) {
    collectElementUsage(element, usageBySnippet, usage);
  }
  for (const auto &[slotName, elements] : page.slots) {
    static_cast<void>(slotName);
    for (const Element &element : elements) {
      collectElementUsage(element, usageBySnippet, usage);
    }
  }
  for (const auto &[slotName, elements] : site.slots) {
    static_cast<void>(slotName);
    for (const Element &element : elements) {
      collectElementUsage(element, usageBySnippet, usage);
    }
  }
  return usage;
}

std::expected<SiteFrames, BuildError>
buildSiteFramesImpl(const SiteConfig &site, const ProseContext &prose,
                    const SiteGraph &graph, const SnippetSet *snippets) {
  SiteFrames frames;
  const tpl::FrameList navFrames = makeNavigationFrames(site);

  tpl::FrameMap sharedSlots;
  for (const auto &[slotName, slotElements] : site.slots) {
    std::expected<tpl::FrameList, BuildError> slotFrames = buildSlotFrames(
        slotElements, prose,
        "failed to build shared slot '" + std::string{slotName} + "'");
    if (!slotFrames) {
      return std::unexpected(slotFrames.error());
    }
    sharedSlots.emplace(std::string{slotName}, std::move(*slotFrames));
  }

  std::map<std::string, TemplateUsage, std::less<>> usageBySnippet;
  if (snippets != nullptr) {
    for (const auto &[name, nodes] : snippets->nodes) {
      TemplateUsage usage;
      collectNodeUsage(nodes, usage);
      usageBySnippet.emplace(name, std::move(usage));
    }
  }

  frames.pages.reserve(site.pages.size());

  for (const Page &page : site.pages) {
    UsageFilter filter;
    TemplateUsage usage;
    if (snippets != nullptr) {
      usage = collectPageUsage(page, site, usageBySnippet);
      filter.usage = &usage;
    }
    std::expected<tpl::Frame, BuildError> pageFrame = buildPageFrame(
        site, page, graph, prose, navFrames, sharedSlots, filter);
    if (!pageFrame) {
      return std::unexpected(pageFrame.error());
    }
    frames.pages.push_back(std::move(*pageFrame));
  }

  return frames;
}

} // namespace

std::expected<SiteFrames, BuildError>
buildSiteFrames(const SiteConfig &site,
                const std::filesystem::path &proseDirectory) {
  return buildSiteFrames(site, proseDirectory, SiteGraph{site});
}

std::expected<SiteFrames, BuildError>
buildSiteFrames(const SiteConfig &site,
                const std::filesystem::path &proseDirectory,
                const SiteGraph &graph) {
  prose::Cache proseCache;
  ProseContext prose{proseDirectory, proseCache};
  return buildSiteFramesImpl(site, prose, graph, nullptr);
}

std::expected<SiteFrames, BuildError>
buildSiteFrames(const SiteConfig &site,
                const std::filesystem::path &proseDirectory,
                const SiteGraph &graph, prose::Cache &proseCache,
                const SnippetSet &snippets) {
  ProseContext prose{proseDirectory, proseCache};
  return buildSiteFramesImpl(site, prose, graph, &snippets);
}

std::expected<RenderResult, BuildError>
renderSite(const SiteConfig &site, const SnippetSet &snippets,
           const SiteFrames &frames, bool keepHtml,
           const RenderedPageVisitor &visitor) {
  const auto &nodes = snippets.nodes;
  std::set<std::string> seenPaths;
  RenderResult result;
  if (keepHtml) {
    result.pages.reserve(site.pages.size());
  }
  result.events.reserve(site.pages.size());

  for (size_t index = 0; index < site.pages.size(); ++index) {
    const Page &page = site.pages[index];
    if (page.path.empty()) {
      return std::unexpected(BuildError{"page has an empty path"});
    }
    if (!seenPaths.insert(page.path).second) {
      return std::unexpected(
          BuildError{"duplicate page path '" + page.path + "'"});
    }
    const std::string extension =
        std::filesystem::path(page.path).extension().string();
    if (extension != ".html" && extension != ".htm") {
      return std::unexpected(BuildError{"page path '" + page.path +
                                        "' does not have an .html extension"});
    }

    const auto layout = nodes.find(page.layout);
    if (layout == nodes.end()) {
      return std::unexpected(BuildError{"page '" + page.path +
                                        "': unknown layout snippet '" +
                                        page.layout + "'"});
    }

    std::string html;
    std::vector<tpl::ResolutionEvent> pageEvents;
    const std::expected<void, BuildError> renderResult = tpl::renderTemplate(
        layout->second, frames.pages[index], nodes, html, &pageEvents);
    if (!renderResult) {
      return std::unexpected(
          wrapError(renderResult, "Failed to render page '" + page.path + "'"));
    }
    RenderedPage out;
    out.path = page.path;
    out.html = std::move(html);
    if (visitor) {
      visitor(out);
    }
    if (keepHtml) {
      result.pages.push_back(std::move(out));
    }
    result.events.push_back(std::move(pageEvents));
  }
  return result;
}

std::expected<void, BuildError>
writeRenderedPages(const std::vector<RenderedPage> &pages,
                   const std::filesystem::path &outputDirectory) {
  std::error_code ec;
  std::filesystem::create_directories(outputDirectory, ec);
  if (ec) {
    return std::unexpected(BuildError{"can't create output directory " +
                                      outputDirectory.string() + ": " +
                                      ec.message()});
  }

  for (const RenderedPage &page : pages) {
    const std::expected<void, BuildError> writeResult =
        writeFileAtomic(outputDirectory / page.path, page.html);
    if (!writeResult) {
      return std::unexpected(
          wrapError(writeResult, "Failed to write " + page.path.string()));
    }
  }

  return {};
}

} // namespace s3g
