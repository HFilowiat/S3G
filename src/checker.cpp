// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "checker.hpp"
#include "html_checker.hpp"
#include "prose.hpp"
#include "renderer.hpp"
#include "template.hpp"
#include <algorithm>
#include <chrono>
#include <expected>
#include <filesystem>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace s3g {
namespace {

bool isAsciiAlpha(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool isAsciiAlnum(char c) { return isAsciiAlpha(c) || (c >= '0' && c <= '9'); }

/// @brief Decides whether a link target should be validated against site pages.
/// Scheme-prefixed URLs (https:, mailto:, tel:, ...) and #anchors point away
/// from or inside the current document and are never checked.
/// @param target Raw href/link target.
/// @return true for relative or root-absolute internal targets.
bool isInternalLink(std::string_view target) {
  if (target.empty() || target.front() == '#') {
    return false;
  }
  // RFC 3986 scheme: letter followed by letters/digits/+/-/. then ':'.
  const size_t colon = target.find(':');
  if (colon != std::string_view::npos && colon > 0 && isAsciiAlpha(target[0])) {
    bool validScheme = true;
    for (size_t i = 1; i < colon; ++i) {
      const char c = target[i];
      if (!isAsciiAlnum(c) && c != '+' && c != '-' && c != '.') {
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

/// @brief Normalizes a stored page path to comparison form: lexically
/// normal, forward slashes. Applied identically to page paths and resolved
/// link targets so both sides of every comparison share one canonical form.
/// @param pagePath Page path exactly as written in the config.
/// @return The normalized path.
std::string normalizePagePath(const std::string &pagePath) {
  return std::filesystem::path{pagePath}.lexically_normal().generic_string();
}

/// @brief Resolves an internal link target to comparison form.
/// Root-absolute targets ("/about.html") resolve against the site root;
/// relative targets resolve against baseDirectory, which callers derive from
/// where the link ships: the site root for nav links, or the containing
/// page's directory for element values and prose links (a browser resolves
/// them against the published page URL, not against the config or the prose
/// source file).
/// @param target Internal target exactly as written in config or prose.
/// @param baseDirectory Directory the target resolves against.
/// @return The normalized target, or nullopt when it escapes the site root.
std::optional<std::string>
resolveInternalTarget(std::string_view target,
                      const std::filesystem::path &baseDirectory) {
  if (target.empty()) {
    return std::nullopt;
  }
  // Root-absolute targets ignore the resolution base entirely; relative ones
  // are joined with it before normalization.
  const std::filesystem::path resolved =
      target.starts_with('/')
          ? std::filesystem::path{target.substr(1)}.lexically_normal()
          : (baseDirectory / target).lexically_normal();
  // After normalization any surviving ".." component sits at the front and
  // points outside the generated site; such targets can only ever 404.
  for (const std::filesystem::path &component : resolved) {
    if (component == "..") {
      return std::nullopt;
    }
  }
  return resolved.generic_string();
}

} // namespace

std::set<std::string> buildPagePaths(const s3g::SiteConfig &site) {
  std::set<std::string> paths;
  for (const Page &page : site.pages) {
    paths.insert(normalizePagePath(page.path));
  }
  return paths;
}

namespace {

/// @brief Directory a page's own relative links resolve against: the page's
/// parent directory, or the site root for top-level pages.
/// @param pagePath Page path as written in the config.
/// @return The resolution base directory.
std::filesystem::path pageBaseDirectory(const std::string &pagePath) {
  const std::filesystem::path parent =
      std::filesystem::path{pagePath}.parent_path();
  return parent.empty() ? std::filesystem::path{"."} : parent;
}

/// @brief Records a target when it does not match any generated page.
/// @param sourcePage Page the link originates from.
/// @param rawTarget Link target exactly as written.
/// @param baseDirectory Directory rawTarget resolves against.
/// @param pagePaths All generated page paths in normalized form.
/// @param broken Findings appended here.
void reportIfBroken(const std::string &sourcePage, const std::string &rawTarget,
                    const std::filesystem::path &baseDirectory,
                    const std::set<std::string> &pagePaths,
                    std::vector<s3g::LinkCheckResult> &broken) {
  const std::optional<std::string> resolved =
      resolveInternalTarget(rawTarget, baseDirectory);
  if (!resolved || !pagePaths.contains(*resolved)) {
    broken.push_back({sourcePage, rawTarget});
  }
}

/// @brief Collects internal link targets from a prose tree, in document
/// order. External targets are filtered later by reportIfBroken's caller via
/// isInternalLink.
void collectProseTargets(const s3g::prose::Node &node,
                         std::vector<std::string> &targets) {
  if (node.kind == prose::NodeKind::Link && isInternalLink(node.data)) {
    targets.push_back(node.data);
  }
  for (const s3g::prose::Node &child : node.children) {
    collectProseTargets(child, targets);
  }
}

/// @brief Checks element values that look like internal links and prose
/// loaded via `from`, recursing through nested child elements.
/// Prose referenced by the config is guaranteed to parse: renderSite runs
/// first on both call paths and fails the build otherwise, so unparsable
/// files are skipped here rather than turned into link errors.
/// @param element Element whose values are inspected.
/// @param sourcePage Owning page path.
/// @param baseDirectory Directory element links resolve against.
/// @param proseDirectory Directory `from` paths are resolved against.
/// @param pagePaths All generated page paths in normalized form.
/// @param broken Findings appended here.
void checkElementLinks(const Element &element, const std::string &sourcePage,
                       const std::filesystem::path &baseDirectory,
                       const std::filesystem::path &proseDirectory,
                       const std::set<std::string> &pagePaths,
                       std::vector<LinkCheckResult> &broken) {
  for (const auto &[key, value] : element.values) {
    static_cast<void>(key);
    if ((value.ends_with(".html") || value.ends_with(".htm")) &&
        isInternalLink(value)) {
      reportIfBroken(sourcePage, value, baseDirectory, pagePaths, broken);
    }
  }
  for (const auto &[slotName, slotElements] : element.slots) {
    static_cast<void>(slotName);
    for (const Element &child : slotElements) {
      checkElementLinks(child, sourcePage, baseDirectory, proseDirectory,
                        pagePaths, broken);
    }
  }
  if (element.from) {
    const std::expected<prose::Node, BuildError> parsed =
        prose::parseFile(proseDirectory / *element.from);
    if (!parsed) {
      return;
    }
    std::vector<std::string> targets;
    collectProseTargets(*parsed, targets);
    for (const std::string &target : targets) {
      reportIfBroken(sourcePage, target, baseDirectory, pagePaths, broken);
    }
  }
}

/// @brief Decides whether a string is a valid ISO 8601 calendar date
/// (YYYY-MM-DD). Shape is checked first so only digit runs reach chrono,
/// which rejects impossible combinations like 2026-02-31.
/// @param date Candidate date string.
/// @return true when the date exists on the calendar.
bool isValidIsoDate(std::string_view date) {
  if (date.size() != 10 || date[4] != '-' || date[7] != '-') {
    return false;
  }
  for (size_t i = 0; i < date.size(); ++i) {
    if (i == 4 || i == 7) {
      continue;
    }
    if (date[i] < '0' || date[i] > '9') {
      return false;
    }
  }
  const auto digits = [](std::string_view run) {
    int value = 0;
    for (const char c : run) {
      value = value * 10 + (c - '0');
    }
    return value;
  };
  const std::chrono::year_month_day ymd{
      std::chrono::year{digits(date.substr(0, 4))},
      std::chrono::month{static_cast<unsigned>(digits(date.substr(5, 2)))},
      std::chrono::day{static_cast<unsigned>(digits(date.substr(8, 2)))}};
  return ymd.ok();
}

} // namespace

std::vector<LinkCheckResult>
checkInternalLinks(const SiteConfig &site,
                   const std::filesystem::path &proseDirectory,
                   const std::set<std::string> &pagePaths) {
  std::vector<LinkCheckResult> broken;

  for (const NavLink &link : site.nav) {
    if (isInternalLink(link.href)) {
      reportIfBroken("nav", link.href, ".", pagePaths, broken);
    }
  }

  for (const Page &page : site.pages) {
    const std::filesystem::path base = pageBaseDirectory(page.path);
    for (const Element &element : page.elements) {
      checkElementLinks(element, page.path, base, proseDirectory, pagePaths,
                        broken);
    }
    for (const auto &[slotName, slotElements] : page.slots) {
      static_cast<void>(slotName);
      for (const Element &element : slotElements) {
        checkElementLinks(element, page.path, base, proseDirectory, pagePaths,
                          broken);
      }
    }
    for (const auto &[slotName, slotElements] : site.slots) {
      static_cast<void>(slotName);
      for (const Element &element : slotElements) {
        checkElementLinks(element, page.path, base, proseDirectory, pagePaths,
                          broken);
      }
    }
  }
  return broken;
}

std::vector<MetadataWarning> checkMetadata(const SiteConfig &site) {
  std::vector<MetadataWarning> warnings;

  for (const Page &page : site.pages) {

    if (page.description.empty()) {
      warnings.push_back({page.path, "description", "Page has no description"});
    }

    if (page.date.empty()) {
      warnings.push_back({page.path, "date", "Page has no date"});
    } else if (!isValidIsoDate(page.date)) {
      warnings.push_back({page.path, "date",
                          "Page date '" + page.date +
                              "' is not a valid ISO 8601 date (YYYY-MM-DD)"});
    }
  }

  return warnings;
}

namespace {

/// @brief A value or list reference found inside a compiled snippet.
struct TemplateReference {
  std::string snippet;
  size_t byteOffset{0};
};

/// @brief Generator-injected structural names; exempt from unused reporting.
const std::set<std::string> &plumbingNames() {
  static const std::set<std::string> names{"href", "text", "prose", "name"};
  return names;
}

/// @brief Collects every value/list name referenced by a node tree.
/// @param nodes Nodes to walk.
/// @param snippet Owning snippet stem recorded per reference.
/// @param out First occurrence per name wins.
void collectReferences(const std::vector<tpl::Node> &nodes,
                       const std::string &snippet,
                       std::map<std::string, TemplateReference> &out,
                       std::map<std::string, TemplateReference> &outSlots) {
  for (const tpl::Node &node : nodes) {
    if (node.kind == tpl::Node::Kind::Value ||
        node.kind == tpl::Node::Kind::When ||
        node.kind == tpl::Node::Kind::Each) {
      out.try_emplace(node.name, TemplateReference{snippet, node.byteOffset});
    }
    if (node.kind == tpl::Node::Kind::Slot) {
      outSlots.try_emplace(node.name,
                           TemplateReference{snippet, node.byteOffset});
    }
    if (!node.children.empty()) {
      collectReferences(node.children, snippet, out, outSlots);
    }
  }
}

/// @brief Adds every frame-visible name an element subtree provides.
void collectElementNames(const Element &element,
                         std::set<std::string> &provided, bool &hasProseSource,
                         bool &hasNamedEntry,
                         std::set<std::string> &providedSlots) {
  for (const auto &[key, value] : element.values) {
    static_cast<void>(value);
    provided.insert(key);
  }
  for (const auto &[slotName, slotElements] : element.slots) {
    providedSlots.insert(slotName);
    for (const Element &child : slotElements) {
      collectElementNames(child, provided, hasProseSource, hasNamedEntry,
                          providedSlots);
    }
  }
  if (element.lists) {
    for (const auto &[listName, entries] : *element.lists) {
      provided.insert(listName);
      for (const ListEntry &entry : entries) {
        for (const auto &[key, value] : entry.data) {
          static_cast<void>(value);
          provided.insert(key);
        }
        if (!entry.name.empty()) {
          hasNamedEntry = true;
        }
      }
    }
  }
  if (element.from) {
    hasProseSource = true;
  }
}

/// @brief Converts a snippet-relative byte offset into line and column.
/// @param snippets Snippet set holding the raw snippet sources.
/// @param snippet Snippet stem.
/// @param byteOffset Byte offset inside that snippet.
/// @return One-based {line, column}, 0:0 when the source is unknown.
std::pair<size_t, size_t> snippetCoordinates(const SnippetSet &snippets,
                                             std::string_view snippet,
                                             size_t byteOffset) {
  const std::map<std::string, std::string>::const_iterator src =
      snippets.sources.find(std::string{snippet});
  if (src == snippets.sources.end()) {
    return {0, 0};
  }
  return s3g::tpl::offsetToLineCol(src->second, byteOffset);
}

/// @brief Value/list lookup that mirrors template.cpp's Scope exactly, so
/// soundness resolves the same scopes the renderer does.
class FrameScope {
public:
  std::vector<const s3g::tpl::Frame *> stack;

  /// @brief Finds a value walking the scope innermost-out.
  /// @param name Value key.
  /// @return The value, or nullptr when missing.
  const std::string *lookupValue(std::string_view name) const {
    for (const s3g::tpl::Frame *frame : std::ranges::reverse_view(stack)) {
      const std::map<std::string, std::string>::const_iterator found =
          frame->values.find(std::string{name});
      if (found != frame->values.end()) {
        return &found->second;
      }
    }
    return nullptr;
  }

  /// @brief Finds a list walking the scope innermost-out.
  /// @param name List key.
  /// @return The list, or nullptr when missing.
  const std::vector<s3g::tpl::Frame> *lookupList(std::string_view name) const {
    for (const s3g::tpl::Frame *frame : std::ranges::reverse_view(stack)) {
      const std::map<std::string, std::vector<s3g::tpl::Frame>>::const_iterator
          found = frame->lists.find(std::string{name});
      if (found != frame->lists.end()) {
        return &found->second;
      }
    }
    return nullptr;
  }
};

/// @brief Appends one missing-reference finding with snippet coordinates.
void addMissing(std::vector<s3g::SoundnessWarning> &warnings,
                const s3g::SnippetSet &snippets, const std::string &snippet,
                size_t byteOffset, const std::string &name, bool isSlot,
                const std::string &pagePath) {
  const auto [line, column] = snippetCoordinates(snippets, snippet, byteOffset);
  warnings.push_back(SoundnessWarning{snippet, line, column, name, true, isSlot,
                                      "in '" + pagePath + "'"});
}

/// @brief Collects the slot names the nodes of one snippet reference, used
/// to recurse only into the child frames a snippet actually renders.
void collectReferencedSlots(const std::vector<s3g::tpl::Node> &nodes,
                            std::set<std::string> &out) {
  for (const tpl::Node &node : nodes) {
    if (node.kind == tpl::Node::Kind::Slot) {
      out.insert(node.name);
    }
    if (!node.children.empty()) {
      collectReferencedSlots(node.children, out);
    }
  }
}

/// @brief Cross-references one frame's snippet nodes against the
/// runtime scope. Descending into {{#each}} pushes each item frame on the
/// scope (matching the renderer); {{#when}} keeps the current scope; slots
/// resolve against the innermost frame, exactly like template.cpp.
/// @param frame Frame owning the nodes (supplies the snippet stem).
/// @param nodes Nodes to check.
/// @param snippets Compiled snippets.
/// @param hasNamedEntry true when some list entry anywhere injects 'name'.
/// @param scope Innermost-out scope chain (mirrors the renderer).
/// @param pagePath Owning page path for attribution.
/// @param warnings Missing-reference findings appended here.
void checkFrameNodes(const s3g::tpl::Frame &frame,
                     const std::vector<tpl::Node> &nodes,
                     const SnippetSet &snippets, bool hasNamedEntry,
                     FrameScope &scope, const std::string &pagePath,
                     std::vector<SoundnessWarning> &warnings) {
  for (const s3g::tpl::Node &node : nodes) {
    switch (node.kind) {
    case s3g::tpl::Node::Kind::Text:
      break;

    case s3g::tpl::Node::Kind::Value:
      if (scope.lookupValue(node.name) == nullptr &&
          !(node.name == "name" && hasNamedEntry)) {
        addMissing(warnings, snippets, frame.snippet, node.byteOffset,
                   node.name, false, pagePath);
      }
      break;

    case s3g::tpl::Node::Kind::When: {
      // Mirror the renderer: the branch renders when the value is truthy or
      // the list is non-empty; only then do its children run and only then
      // are their references checked. Assumes a falsy branch is a deliberate
      // choice by the user, while an absent name is still a finding.
      const std::string *value = scope.lookupValue(node.name);
      const std::vector<tpl::Frame> *list = scope.lookupList(node.name);
      if (value == nullptr && list == nullptr) {
        addMissing(warnings, snippets, frame.snippet, node.byteOffset,
                   node.name, false, pagePath);
        break;
      }
      const bool shown = (value != nullptr && tpl::isTruthy(*value)) ||
                         (list != nullptr && !list->empty());
      if (shown) {
        checkFrameNodes(frame, node.children, snippets, hasNamedEntry, scope,
                        pagePath, warnings);
      }
      break;
    }

    case s3g::tpl::Node::Kind::Each: {
      const std::vector<s3g::tpl::Frame> *list = scope.lookupList(node.name);
      if (list == nullptr) {
        addMissing(warnings, snippets, frame.snippet, node.byteOffset,
                   node.name, false, pagePath);
        break;
      }
      for (const s3g::tpl::Frame &item : *list) {
        s3g::FrameScope itemScope = scope;
        itemScope.stack.push_back(&item);
        checkFrameNodes(frame, node.children, snippets, hasNamedEntry,
                        itemScope, pagePath, warnings);
      }
      break;
    }

    case s3g::tpl::Node::Kind::Slot: {
      const s3g::tpl::Frame &current = *scope.stack.back();
      if (current.slots.find(node.name) == current.slots.end()) {
        addMissing(warnings, snippets, frame.snippet, node.byteOffset,
                   node.name, true, pagePath);
      }
      break;
    }
    }
  }
}

/// @brief Validates one frame against its exact scope, then recurses into
/// the child frames of every slot the snippet references.
void checkFrame(const tpl::Frame &frame, const SnippetSet &snippets,
                bool hasNamedEntry, FrameScope &scope,
                const std::string &pagePath,
                std::vector<SoundnessWarning> &warnings) {
  const std::map<std::string, std::vector<tpl::Node>>::const_iterator found =
      snippets.nodes.find(frame.snippet);
  if (found == snippets.nodes.end()) {
    // Unknown snippets are hard render errors reported at build time.
    return;
  }

  checkFrameNodes(frame, found->second, snippets, hasNamedEntry, scope,
                  pagePath, warnings);

  std::set<std::string> referencedSlots;
  collectReferencedSlots(found->second, referencedSlots);
  for (const std::string &slotName : referencedSlots) {
    const std::map<std::string, std::vector<tpl::Frame>>::const_iterator
        foundSlot = frame.slots.find(slotName);
    if (foundSlot == frame.slots.end()) {
      continue;
    }
    for (const tpl::Frame &child : foundSlot->second) {
      FrameScope childScope = scope;
      childScope.stack.push_back(&child);
      checkFrame(child, snippets, hasNamedEntry, childScope, pagePath,
                 warnings);
    }
  }
}

/// @brief Scope-insensitive missing pass, used only when the frame tree
/// cannot be built (audit must not fail over unreadable prose).
void appendSiteWideMissing(
    const std::map<std::string, TemplateReference> &references,
    const std::map<std::string, TemplateReference> &slotReferences,
    const std::set<std::string> &provided,
    const std::set<std::string> &providedSlots, const SnippetSet &snippets,
    std::vector<SoundnessWarning> &warnings) {
  for (const auto &[name, ref] : references) {
    if (provided.contains(name)) {
      continue;
    }
    const auto [line, column] =
        snippetCoordinates(snippets, ref.snippet, ref.byteOffset);
    warnings.push_back(
        SoundnessWarning{ref.snippet, line, column, name, true, false, {}});
  }
  for (const auto &[name, ref] : slotReferences) {
    if (providedSlots.contains(name)) {
      continue;
    }
    const auto [line, column] =
        snippetCoordinates(snippets, ref.snippet, ref.byteOffset);
    warnings.push_back(
        SoundnessWarning{ref.snippet, line, column, name, true, true, {}});
  }
}

} // namespace

/// @brief Core soundness pass. Walks each page's exact frame tree when
/// available (frames), otherwise builds it from proseDirectory, falling back
/// to the scope-insensitive heuristic when frame building fails.
std::vector<SoundnessWarning>
checkTemplateSoundnessImpl(const SiteConfig &site, const SnippetSet &snippets,
                           const std::filesystem::path &proseDirectory,
                           const SiteFrames *frames) {
  std::map<std::string, TemplateReference> references;
  std::map<std::string, TemplateReference> slotReferences;
  for (const auto &[name, nodes] : snippets.nodes) {
    collectReferences(nodes, name, references, slotReferences);
  }

  std::set<std::string> provided;
  provided.insert({"siteTitle", "title", "date", "description"});
  if (site.jsonLd) {
    provided.insert("jsonLd");
  }
  if (site.openGraph) {
    provided.insert("openGraph");
  }
  provided.insert({"href", "text"});

  bool hasProseSource = false;
  bool hasNamedEntry = false;
  std::set<std::string> providedSlots{"body"};
  if (!site.nav.empty()) {
    providedSlots.insert("navbar");
    providedSlots.insert("navLinks");
  }
  for (const auto &[slotName, slotElements] : site.slots) {
    providedSlots.insert(slotName);
    for (const Element &element : slotElements) {
      collectElementNames(element, provided, hasProseSource, hasNamedEntry,
                          providedSlots);
    }
  }
  for (const Page &page : site.pages) {
    // NOTE: Custom page fields count as provided at page scope; an unreferenced
    // one still warns, so a typo like 'titel:' will still be a 'finding'.
    for (const auto &[key, value] : page.values) {
      static_cast<void>(value);
      provided.insert(key);
    }
    for (const Element &element : page.elements) {
      collectElementNames(element, provided, hasProseSource, hasNamedEntry,
                          providedSlots);
    }
    for (const auto &[slotName, slotElements] : page.slots) {
      providedSlots.insert(slotName);
      for (const Element &element : slotElements) {
        collectElementNames(element, provided, hasProseSource, hasNamedEntry,
                            providedSlots);
      }
    }
  }
  if (hasProseSource) {
    provided.insert("prose");
  }
  if (hasNamedEntry) {
    provided.insert("name");
  }

  std::vector<SoundnessWarning> warnings;

  const SiteFrames *activeFrames = frames;
  std::expected<SiteFrames, BuildError> builtFrames =
      std::unexpected(BuildError{});
  if (activeFrames == nullptr) {
    const std::expected<SiteFrames, BuildError> candidate =
        buildSiteFrames(site, proseDirectory);
    if (candidate) {
      builtFrames = *candidate;
      activeFrames = &*builtFrames;
    }
  }

  if (activeFrames != nullptr) {
    for (size_t index = 0;
         index < activeFrames->pages.size() && index < site.pages.size();
         ++index) {
      FrameScope scope;
      scope.stack.push_back(&activeFrames->pages[index]);
      checkFrame(activeFrames->pages[index], snippets, hasNamedEntry, scope,
                 site.pages[index].path, warnings);
    }
  } else {
    appendSiteWideMissing(references, slotReferences, provided, providedSlots,
                          snippets, warnings);
  }

  for (const std::string &name : provided) {
    if (!references.contains(name) && !plumbingNames().contains(name)) {
      warnings.push_back(SoundnessWarning{
          .name = name,
          .missing = false,
          .hint = (name == "jsonLd" || name == "openGraph")
                      ? "add {{" + name +
                            "}} to page.html or disable it in the config"
                      : ""});
    }
  }

  for (const std::string &name : providedSlots) {
    if (!slotReferences.contains(name)) {
      warnings.push_back(
          SoundnessWarning{.name = name, .missing = false, .isSlot = true});
    }
  }

  return warnings;
}

/// @brief Cross-references names snippets read against the site. Missing
/// references are resolved against each rendered frame's exact scope chain
/// (same rules as the renderer), so findings carry the concrete snippet
/// line:column plus the page where the reference fails; unused provided
/// values stay a site-wide pass. Falls back to a scope-insensitive heuristic
/// when the frame tree cannot be built.
std::vector<SoundnessWarning>
checkTemplateSoundness(const SiteConfig &site, const SnippetSet &snippets,
                       const std::filesystem::path &proseDirectory) {
  return checkTemplateSoundnessImpl(site, snippets, proseDirectory, nullptr);
}

AuditReport runAudit(const SiteConfig &site, const SnippetSet &snippets,
                     const std::filesystem::path &proseDirectory,
                     const SiteFrames *frames) {
  AuditReport report;

  const std::set<std::string> pagePaths = buildPagePaths(site);
  report.brokenLinks = checkInternalLinks(site, proseDirectory, pagePaths);
  report.metadataWarnings = checkMetadata(site);
  report.soundnessWarnings =
      checkTemplateSoundnessImpl(site, snippets, proseDirectory, frames);

  return report;
}

/// @brief Runs a full site audit, renders pages in memory and checks links,
/// metadata, soundness and basic accessibility. Creates no files.
/// @param site Parsed site config
/// @param snippets Snippet set compiled by loadSnippets
/// @param proseDirectory Directory that contains prose files
/// @return DoctorReport on success, or the failure reason
std::expected<DoctorReport, BuildError>
runDoctor(const SiteConfig &site, const SnippetSet &snippets,
          const std::filesystem::path &proseDirectory) {
  // One frame build serves both rendering and the soundness pass, so prose
  // is parsed exactly once.
  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(site, proseDirectory);
  if (!frames) {
    return std::unexpected(wrapError(frames, "render failed"));
  }

  const std::expected<std::vector<RenderedPage>, BuildError> pages =
      renderSite(site, snippets, proseDirectory, *frames);
  if (!pages) {
    return std::unexpected(wrapError(pages, "render failed"));
  }

  DoctorReport report;
  report.audit = runAudit(site, snippets, proseDirectory, &*frames);

  for (const RenderedPage &page : *pages) {
    std::vector<DoctorIssue> issues =
        checkAccessibility(page.html, page.path.string());
    report.accessibilityIssues.insert(report.accessibilityIssues.end(),
                                      std::make_move_iterator(issues.begin()),
                                      std::make_move_iterator(issues.end()));
  }

  report.linkErrorCount = static_cast<int>(report.audit.brokenLinks.size());
  report.metadataWarningCount =
      static_cast<int>(report.audit.metadataWarnings.size());
  report.accessibilityErrorCount = static_cast<int>(std::ranges::count_if(
      report.accessibilityIssues, [](const DoctorIssue &issue) {
        return issue.severity == IssueSeverity::Error;
      }));
  report.accessibilityWarningCount =
      static_cast<int>(report.accessibilityIssues.size()) -
      report.accessibilityErrorCount;

  return report;
}

} // namespace s3g
