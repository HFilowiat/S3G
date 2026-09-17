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
/// order. External targets are filtered by isInternalLink.
void collectProseTargets(const s3g::prose::Node &node,
                         std::vector<std::string> &targets) {
  s3g::prose::visitNodes(node, prose::NodeKind::Link,
                         [&](const prose::Node &link) {
                           if (isInternalLink(link.data)) {
                             targets.push_back(link.data);
                           }
                         });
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

/// @brief Value/list and slot references collected from a node tree.
struct TemplateReferences {
  std::map<std::string, TemplateReference> values;
  std::map<std::string, TemplateReference> slots;

  /// @brief Collects every value/list name referenced by a node tree.
  /// @param nodes Nodes to walk.
  /// @param snippet Owning snippet stem recorded per reference.
  void collect(const std::vector<tpl::Node> &nodes, std::string_view snippet) {
    for (const tpl::Node &node : nodes) {
      if (node.kind == tpl::Node::Kind::Value ||
          node.kind == tpl::Node::Kind::When ||
          node.kind == tpl::Node::Kind::Each) {
        values.try_emplace(node.name, TemplateReference{std::string{snippet},
                                                        node.byteOffset});
      }
      if (node.kind == tpl::Node::Kind::Slot) {
        slots.try_emplace(node.name, TemplateReference{std::string{snippet},
                                                       node.byteOffset});
      }
      if (!node.children.empty()) {
        collect(node.children, snippet);
      }
    }
  }
};

/// @brief Frame-visible names an element subtree provides.
struct ElementNames {
  std::set<std::string> provided;
  std::set<std::string> providedSlots;
  bool hasProseSource = false;
  bool hasNamedEntry = false;

  /// @brief Adds every frame-visible name an element subtree provides.
  void collect(const Element &element) {
    for (const auto &[key, value] : element.values) {
      static_cast<void>(value);
      provided.insert(key);
    }
    for (const auto &[slotName, slotElements] : element.slots) {
      providedSlots.insert(slotName);
      for (const Element &child : slotElements) {
        collect(child);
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
};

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

/// @brief Appends one missing-reference finding with snippet coordinates.
void addMissing(std::vector<s3g::SoundnessWarning> &warnings,
                const s3g::SnippetSet &snippets, const std::string &snippet,
                size_t byteOffset, const std::string &name, bool isSlot,
                const std::string &pagePath) {
  const auto [line, column] = snippetCoordinates(snippets, snippet, byteOffset);
  warnings.push_back(SoundnessWarning{snippet, line, column, name, true, isSlot,
                                      "in '" + pagePath + "'"});
}

} // namespace

/// @brief Core soundness pass. Missing references come from the renderer's own
/// resolution log; unused provided values/slots stay a site-wide static scan
/// of the config against the compiled snippets.
std::vector<SoundnessWarning> checkTemplateSoundnessImpl(
    const SiteConfig &site, const SnippetSet &snippets,
    const std::vector<std::vector<tpl::ResolutionEvent>> &events) {
  TemplateReferences references;
  for (const auto &[name, nodes] : snippets.nodes) {
    references.collect(nodes, name);
  }

  ElementNames names;
  const std::set<std::string> injected = generatorProvidedValues(site);
  names.provided.insert(injected.begin(), injected.end());

  names.providedSlots.insert(std::string{reservedBodySlot});
  if (!site.nav.empty()) {
    names.provided.insert("nav");
  }
  for (const auto &[slotName, slotElements] : site.slots) {
    names.providedSlots.insert(slotName);
    for (const Element &element : slotElements) {
      names.collect(element);
    }
  }
  for (const Page &page : site.pages) {
    // NOTE: Custom page fields count as provided at page scope; an unreferenced
    // one still warns, so a typo like 'titel:' will still be a 'finding'.
    for (const auto &[key, value] : page.values) {
      static_cast<void>(value);
      names.provided.insert(key);
    }
    for (const Element &element : page.elements) {
      names.collect(element);
    }
    for (const auto &[slotName, slotElements] : page.slots) {
      names.providedSlots.insert(slotName);
      for (const Element &element : slotElements) {
        names.collect(element);
      }
    }
  }
  if (names.hasProseSource) {
    names.provided.insert("prose");
  }
  if (names.hasNamedEntry) {
    names.provided.insert("name");
  }

  std::vector<SoundnessWarning> warnings;

  // Missing references: read from the renderer's own resolution log. Events
  // are per-page and parallel to site.pages, so the "in '<page>'" hint and
  // the finding order match the former scope walk exactly.
  for (size_t index = 0; index < events.size() && index < site.pages.size();
       ++index) {
    const std::string &pagePath = site.pages[index].path;
    std::set<std::pair<std::string, size_t>> seen;
    for (const tpl::ResolutionEvent &event : events[index]) {
      if (event.resolved) {
        continue;
      }
      // 'name' lists may legitimately omit the entry name; the site-wide
      // ElementNames scan decides whether any entry injects it.
      if (event.kind == tpl::Node::Kind::Value && event.name == "name" &&
          names.hasNamedEntry) {
        continue;
      }
      // {{#each}} re-evaluates its subtree once per iteration, so the same
      // tag reports one event per run; report each finding once per page.
      const std::pair<std::string, size_t> key{event.snippet, event.byteOffset};
      if (!seen.insert(key).second) {
        continue;
      }
      addMissing(warnings, snippets, event.snippet, event.byteOffset,
                 event.name, event.kind == tpl::Node::Kind::Slot, pagePath);
    }
  }

  for (const std::string &name : names.provided) {
    if (!references.values.contains(name) && !plumbingNames().contains(name)) {
      warnings.push_back(SoundnessWarning{
          .name = name,
          .missing = false,
          .hint = (name == "jsonLd" || name == "openGraph")
                      ? "add {{" + name +
                            "}} to page.html or disable it in the config"
                      : ""});
    }
  }

  for (const std::string &name : names.providedSlots) {
    if (!references.slots.contains(name)) {
      warnings.push_back(
          SoundnessWarning{.name = name, .missing = false, .isSlot = true});
    }
  }

  return warnings;
}

/// @brief Cross-references names snippets read against the site. The site is
/// rendered once so the renderer records exactly which references it resolved
/// and which failed; unused provided values stay a site-wide pass. Fails when
/// the frame tree cannot be built or the render fails.
std::expected<std::vector<SoundnessWarning>, BuildError>
checkTemplateSoundness(const SiteConfig &site, const SnippetSet &snippets,
                       const std::filesystem::path &proseDirectory) {
  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(site, proseDirectory);
  if (!frames) {
    return std::unexpected(wrapError(frames, "soundness"));
  }
  const std::expected<RenderResult, BuildError> rendered =
      renderSite(site, snippets, *frames);
  if (!rendered) {
    return std::unexpected(wrapError(rendered, "soundness"));
  }
  return checkTemplateSoundnessImpl(site, snippets, rendered->events);
}

AuditReport
runAudit(const SiteConfig &site, const SnippetSet &snippets,
         const std::filesystem::path &proseDirectory,
         const std::vector<std::vector<tpl::ResolutionEvent>> &events) {
  AuditReport report;

  const std::set<std::string> pagePaths = buildPagePaths(site);
  report.brokenLinks = checkInternalLinks(site, proseDirectory, pagePaths);
  report.metadataWarnings = checkMetadata(site);
  report.soundnessWarnings = checkTemplateSoundnessImpl(site, snippets, events);

  return report;
}

/// @brief Runs a full site audit: renders pages in memory, then checks
/// links, metadata, soundness and accessibility. Creates no files.
/// @param site Parsed site config
/// @param snippets Snippet set compiled by loadSnippets
/// @param proseDirectory Directory that contains prose files
/// @return DoctorReport on success, or the failure reason
std::expected<DoctorReport, BuildError>
runDoctor(const SiteConfig &site, const SnippetSet &snippets,
          const std::filesystem::path &proseDirectory) {
  // One frame build serves both rendering and the soundness pass, so prose
  // is parsed exactly once; the render itself records the resolution log.
  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(site, proseDirectory);
  if (!frames) {
    return std::unexpected(wrapError(frames, "render failed"));
  }

  const std::expected<RenderResult, BuildError> rendered =
      renderSite(site, snippets, *frames);
  if (!rendered) {
    return std::unexpected(wrapError(rendered, "render failed"));
  }

  DoctorReport report;
  report.audit = runAudit(site, snippets, proseDirectory, rendered->events);

  for (const RenderedPage &page : rendered->pages) {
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
