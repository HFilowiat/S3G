// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "audit/checker.hpp"
#include "config/content.hpp"
#include "config/graph.hpp"
#include "output/feed.hpp"
#include "core/filesystem.hpp"
#include "prose/prose.hpp"
#include "render/renderer.hpp"
#include "render/template.hpp"
#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace s3g {
namespace {

// Root-absolute targets resolve against site root; relative targets resolve
// against baseDirectory, derived from where the link ships (site root for nav,
// page dir for elements and prose, matching browser resolution against the
// published page URL). Returns nullopt when the target escapes site root.
std::optional<std::string>
resolveInternalTarget(std::string_view target,
                      const std::filesystem::path &baseDirectory) {
  if (target.empty()) {
    return std::nullopt;
  }
  const std::filesystem::path resolved =
      target.starts_with('/')
          ? std::filesystem::path{target.substr(1)}.lexically_normal()
          : (baseDirectory / target).lexically_normal();
  // Any surviving ".." sits at the front and points outside the generated
  // site, so these targets can only ever 404.
  for (const std::filesystem::path &component : resolved) {
    if (component == "..") {
      return std::nullopt;
    }
  }
  return resolved.generic_string();
}

} // namespace

namespace {

// Parent directory, or "." for top-level pages.
std::filesystem::path pageBaseDirectory(const std::string &pagePath) {
  const std::filesystem::path parent =
      std::filesystem::path{pagePath}.parent_path();
  return parent.empty() ? std::filesystem::path{"."} : parent;
}

std::string_view linkPath(std::string_view target) {
  const size_t cut = target.find_first_of("?#");
  return cut == std::string_view::npos ? target : target.substr(0, cut);
}

std::string basenameOf(std::string_view path) {
  return std::filesystem::path{std::string{path}}.filename().generic_string();
}

size_t editDistance(std::string_view left, std::string_view right) {
  std::vector<size_t> previous(right.size() + 1);
  std::vector<size_t> current(right.size() + 1);
  for (size_t index = 0; index <= right.size(); ++index) {
    previous[index] = index;
  }
  for (size_t row = 1; row <= left.size(); ++row) {
    current[0] = row;
    for (size_t column = 1; column <= right.size(); ++column) {
      const size_t cost = left[row - 1] == right[column - 1] ? 0 : 1;
      current[column] = std::min(
          {previous[column] + 1, current[column - 1] + 1,
           previous[column - 1] + cost});
    }
    std::swap(previous, current);
  }
  return previous[right.size()];
}

class PathSuggester {
public:
  explicit PathSuggester(const std::set<std::string> &outputPaths) {
    for (const std::string &path : outputPaths) {
      paths_.insert(path);
      const std::string name = basenameOf(path);
      if (!name.empty()) {
        byBasename_[name].push_back(path);
      }
    }
  }

  [[nodiscard]] bool contains(std::string_view path) const {
    return paths_.contains(path);
  }

  [[nodiscard]] std::optional<std::string>
  nearest(std::string_view target) const {
    const std::string targetName = basenameOf(target);
    if (targetName.empty()) {
      return std::nullopt;
    }

    if (const auto exact = byBasename_.find(targetName);
        exact != byBasename_.end()) {
      return choose(exact->second, target);
    }

    const size_t threshold = std::max<size_t>(2, targetName.size() / 3);
    size_t bestDistance = threshold + 1;
    std::string bestName;
    bool ambiguous = false;
    for (const auto &[name, paths] : byBasename_) {
      static_cast<void>(paths);
      const size_t distance = editDistance(targetName, name);
      if (distance < bestDistance) {
        bestDistance = distance;
        bestName = name;
        ambiguous = false;
      } else if (distance == bestDistance && distance <= threshold) {
        ambiguous = true;
      }
    }
    if (bestDistance > threshold || ambiguous || bestName.empty()) {
      return std::nullopt;
    }
    return choose(byBasename_.at(bestName), target);
  }

private:
  // Prefer a candidate in the same directory as the broken target.
  static std::string choose(const std::vector<std::string> &candidates,
                            std::string_view target) {
    if (candidates.size() == 1) {
      return candidates.front();
    }
    const std::string parent =
        std::filesystem::path{std::string{target}}.parent_path().generic_string();
    for (const std::string &candidate : candidates) {
      if (std::filesystem::path{candidate}.parent_path().generic_string() ==
          parent) {
        return candidate;
      }
    }
    return *std::ranges::min_element(
        candidates, [](const std::string &left, const std::string &right) {
          if (left.size() != right.size()) {
            return left.size() < right.size();
          }
          return left < right;
        });
  }

  std::set<std::string, std::less<>> paths_;
  std::map<std::string, std::vector<std::string>> byBasename_;
};

std::string brokenLinkHint(std::string_view rawTarget,
                           std::string_view resolvedTarget,
                           const PathSuggester &suggester,
                           bool templateHints = true) {
  const std::string_view path = linkPath(rawTarget);
  if (templateHints && !path.empty()) {
    const std::expected<std::string, BuildError> decoded = decodeUrlPath(path);
    if (decoded) {
      const std::optional<std::string> root =
          resolveInternalTarget(*decoded, ".");
      if (root && suggester.contains(*root)) {
        std::string hint =
            "the file exists at the site root; use '{{rootPrefix}}" + *root +
            "'";
        if (root->ends_with(".html") || root->ends_with(".htm")) {
          hint += ", or nav '{{url}}' in shared navigation";
        }
        return hint;
      }
    }
  }

  if (const std::optional<std::string> nearest =
          suggester.nearest(resolvedTarget)) {
    return "did you mean '" + *nearest + "'?";
  }
  return "check the path or add a page/static file at '" +
         std::string{resolvedTarget} + "'";
}

void reportIfBroken(const std::string &sourcePage, const std::string &rawTarget,
                    const std::filesystem::path &baseDirectory,
                    const std::set<std::string> &outputPaths,
                    const PathSuggester &suggester,
                    std::vector<s3g::LinkCheckResult> &broken,
                    bool templateHints = true) {
  const std::string_view path = linkPath(rawTarget);
  if (path.empty()) {
    return;
  }
  // Generated URLs percent-encode path segments; decode before comparing
  // against on-disk page paths. Malformed escapes can only ever 404.
  const std::expected<std::string, BuildError> decoded = decodeUrlPath(path);
  if (!decoded) {
    broken.push_back(
        {sourcePage, rawTarget,
         "the link target contains an invalid percent escape"});
    return;
  }
  const std::optional<std::string> resolved =
      resolveInternalTarget(*decoded, baseDirectory);
  if (!resolved || !outputPaths.contains(*resolved)) {
    const std::string target =
        resolved ? *resolved : std::string{linkPath(rawTarget)};
    broken.push_back({sourcePage, rawTarget,
                      brokenLinkHint(rawTarget, target, suggester,
                                     templateHints)});
  }
}

void collectProseTargets(const s3g::prose::Node &node,
                         std::vector<std::string> &targets) {
  s3g::prose::visitNodes(node, prose::NodeKind::Link,
                         [&](const prose::Node &link) {
                           if (isInternalLink(link.data)) {
                             targets.push_back(link.data);
                           }
                         });
}

// Prose referenced by config is guaranteed to parse because renderSite runs
// first on both call paths and fails the build otherwise, so unparsable files
// are skipped here rather than turned into link errors.
void checkElementLinks(const Element &element, const std::string &sourcePage,
                       const std::filesystem::path &baseDirectory,
                       const std::filesystem::path &proseDirectory,
                       prose::Cache &proseCache,
                       const std::set<std::string> &pagePaths,
                       const PathSuggester &suggester,
                       std::vector<LinkCheckResult> &broken) {
  visitElementTree(element, [&](const Element &current) {
    for (const std::string &value : current.values | std::views::values) {
      if ((value.ends_with(".html") || value.ends_with(".htm")) &&
          isInternalLink(value)) {
        reportIfBroken(sourcePage, value, baseDirectory, pagePaths, suggester,
                        broken);
      }
    }
    if (current.from) {
      const std::expected<prose::Node, BuildError> &parsed =
          proseCache.load(proseDirectory / *current.from);
      if (!parsed) {
        return;
      }
      std::vector<std::string> targets;
      collectProseTargets(*parsed, targets);
      for (const std::string &target : targets) {
        reportIfBroken(sourcePage, target, baseDirectory, pagePaths, suggester,
                        broken);
      }
    }
  });
}

char lowerAscii(char character) {
  return static_cast<char>(
      std::tolower(static_cast<unsigned char>(character)));
}

std::string lowerCopy(std::string_view value) {
  std::string out{value};
  for (char &character : out) {
    character = lowerAscii(character);
  }
  return out;
}

// needle must already be lower-case.
size_t findCaseInsensitive(std::string_view haystack, std::string_view needle,
                           size_t start) {
  if (needle.empty()) {
    return start;
  }
  if (needle.size() > haystack.size()) {
    return std::string_view::npos;
  }
  for (size_t offset = start; offset + needle.size() <= haystack.size();
       ++offset) {
    bool match = true;
    for (size_t index = 0; index < needle.size(); ++index) {
      if (lowerAscii(haystack[offset + index]) != needle[index]) {
        match = false;
        break;
      }
    }
    if (match) {
      return offset;
    }
  }
  return std::string_view::npos;
}

std::string tagName(std::string_view tag) {
  size_t start = 0;
  while (start < tag.size() &&
         std::isspace(static_cast<unsigned char>(tag[start])) != 0) {
    ++start;
  }
  if (start < tag.size() && tag[start] == '/') {
    ++start;
  }
  size_t end = start;
  while (end < tag.size() &&
         std::isspace(static_cast<unsigned char>(tag[end])) == 0 &&
         tag[end] != '/' && tag[end] != '>') {
    ++end;
  }
  return lowerCopy(tag.substr(start, end - start));
}

std::string_view trimView(std::string_view value) {
  size_t begin = 0;
  while (begin < value.size() &&
         std::isspace(static_cast<unsigned char>(value[begin])) != 0) {
    ++begin;
  }
  size_t end = value.size();
  while (end > begin &&
         std::isspace(static_cast<unsigned char>(value[end - 1])) != 0) {
    --end;
  }
  return value.substr(begin, end - begin);
}

void appendSrcsetTargets(std::string_view value,
                         std::vector<std::string> &targets) {
  // Data URIs contain commas and are not useful local file targets.
  if (value.find("data:") != std::string_view::npos) {
    return;
  }
  size_t position = 0;
  while (position <= value.size()) {
    const size_t comma = value.find(',', position);
    std::string_view candidate =
        value.substr(position, comma == std::string_view::npos
                                   ? std::string_view::npos
                                   : comma - position);
    candidate = trimView(candidate);
    const size_t space = candidate.find_first_of(" \t\r\n");
    const std::string_view url =
        space == std::string_view::npos ? candidate : candidate.substr(0, space);
    if (!url.empty()) {
      targets.emplace_back(url);
    }
    if (comma == std::string_view::npos) {
      break;
    }
    position = comma + 1;
  }
}

template <typename Fn>
void forEachAttribute(std::string_view tag, Fn &&fn) {
  size_t position = 0;
  while (position < tag.size()) {
    while (position < tag.size() &&
           std::isspace(static_cast<unsigned char>(tag[position])) != 0) {
      ++position;
    }
    if (position >= tag.size()) {
      break;
    }
    if (tag[position] == '/' || tag[position] == '>') {
      ++position;
      continue;
    }

    const size_t nameStart = position;
    while (position < tag.size() &&
           std::isspace(static_cast<unsigned char>(tag[position])) == 0 &&
           tag[position] != '=' && tag[position] != '/' &&
           tag[position] != '>') {
      ++position;
    }
    const std::string_view attribute =
        tag.substr(nameStart, position - nameStart);

    while (position < tag.size() &&
           std::isspace(static_cast<unsigned char>(tag[position])) != 0) {
      ++position;
    }
    if (position >= tag.size() || tag[position] != '=') {
      continue;
    }
    ++position;
    while (position < tag.size() &&
           std::isspace(static_cast<unsigned char>(tag[position])) != 0) {
      ++position;
    }
    if (position >= tag.size()) {
      break;
    }

    std::string_view value;
    const char quote = tag[position];
    if (quote == '"' || quote == '\'') {
      ++position;
      const size_t end = tag.find(quote, position);
      if (end == std::string_view::npos) {
        break;
      }
      value = tag.substr(position, end - position);
      position = end + 1;
    } else {
      const size_t startValue = position;
      while (position < tag.size() &&
             std::isspace(static_cast<unsigned char>(tag[position])) == 0 &&
             tag[position] != '>') {
        ++position;
      }
      value = tag.substr(startValue, position - startValue);
    }

    fn(attribute, value);
  }
}

std::vector<std::string> extractHtmlTargets(std::string_view html) {
  std::vector<std::string> targets;
  size_t position = 0;
  while ((position = html.find('<', position)) != std::string_view::npos) {
    if (html.substr(position, 4) == "<!--") {
      const size_t close = html.find("-->", position + 4);
      position = close == std::string_view::npos ? html.size() : close + 3;
      continue;
    }
    const size_t close = html.find('>', position + 1);
    if (close == std::string_view::npos) {
      break;
    }
    const std::string_view tag =
        html.substr(position + 1, close - position - 1);
    if (tag.empty() || tag.front() == '/') {
      position = close + 1;
      continue;
    }

    const std::string name = tagName(tag);
    const auto collect = [&targets](std::string_view attribute,
                                    std::string_view value) {
      if (attribute == "srcset") {
        appendSrcsetTargets(value, targets);
      } else if (attribute == "href" || attribute == "src" ||
                 attribute == "poster" || attribute == "action" ||
                 attribute == "data") {
        targets.emplace_back(value);
      }
    };

    if (name == "script" || name == "style") {
      forEachAttribute(tag, collect);
      const std::string closing = "</" + name;
      const size_t closeTag = findCaseInsensitive(html, closing, close + 1);
      if (closeTag == std::string_view::npos) {
        break;
      }
      const size_t end = html.find('>', closeTag);
      position = end == std::string_view::npos ? html.size() : end + 1;
      continue;
    }

    forEachAttribute(tag, collect);
    position = close + 1;
  }
  return targets;
}

bool isCssIdentChar(char character) {
  return std::isalnum(static_cast<unsigned char>(character)) != 0 ||
         character == '_' || character == '-';
}

bool isCssSpace(char character) {
  return character == ' ' || character == '\t' || character == '\r' ||
         character == '\n' || character == '\f';
}

void skipCssSpaceAndComments(std::string_view css, size_t &position) {
  while (position < css.size()) {
    if (isCssSpace(css[position])) {
      ++position;
      continue;
    }
    if (css[position] == '/' && position + 1 < css.size() &&
        css[position + 1] == '*') {
      const size_t end = css.find("*/", position + 2);
      position = end == std::string_view::npos ? css.size() : end + 2;
      continue;
    }
    break;
  }
}

bool matchesCssKeyword(std::string_view css, size_t position,
                       std::string_view keyword) {
  if (position + keyword.size() > css.size()) {
    return false;
  }
  for (size_t index = 0; index < keyword.size(); ++index) {
    if (lowerAscii(css[position + index]) != keyword[index]) {
      return false;
    }
  }
  return position + keyword.size() == css.size() ||
         !isCssIdentChar(css[position + keyword.size()]);
}

bool parseCssString(std::string_view css, size_t &position, std::string &out) {
  if (position >= css.size() ||
      (css[position] != '"' && css[position] != '\'')) {
    return false;
  }
  const char quote = css[position++];
  out.clear();
  while (position < css.size()) {
    const char character = css[position++];
    if (character == quote) {
      return true;
    }
    if (character == '\n' || character == '\r') {
      return false;
    }
    if (character == '\\' && position < css.size()) {
      out.push_back(css[position++]);
      continue;
    }
    out.push_back(character);
  }
  return false;
}

void skipCssString(std::string_view css, size_t &position) {
  const char quote = css[position++];
  while (position < css.size()) {
    const char character = css[position++];
    if (character == '\\' && position < css.size()) {
      ++position;
      continue;
    }
    if (character == quote) {
      return;
    }
  }
}

bool parseCssUrlCall(std::string_view css, size_t &position,
                     std::string &out) {
  if (position >= css.size() || css[position] != '(') {
    return false;
  }
  size_t cursor = position + 1;
  skipCssSpaceAndComments(css, cursor);
  out.clear();
  if (cursor < css.size() &&
      (css[cursor] == '"' || css[cursor] == '\'')) {
    if (!parseCssString(css, cursor, out)) {
      return false;
    }
    skipCssSpaceAndComments(css, cursor);
  } else {
    const size_t start = cursor;
    while (cursor < css.size() && css[cursor] != ')') {
      if (css[cursor] == '\\' && cursor + 1 < css.size()) {
        cursor += 2;
        continue;
      }
      ++cursor;
    }
    size_t begin = start;
    size_t end = cursor;
    while (begin < end && isCssSpace(css[begin])) {
      ++begin;
    }
    while (end > begin && isCssSpace(css[end - 1])) {
      --end;
    }
    out = std::string{css.substr(begin, end - begin)};
  }
  if (cursor >= css.size() || css[cursor] != ')') {
    return false;
  }
  position = cursor + 1;
  return !out.empty();
}

// Extracts only url() and @import references, skipping comments and ordinary
// strings. image-set() and src() are out of scope.
std::vector<std::string> extractCssTargets(std::string_view css) {
  std::vector<std::string> targets;
  size_t position = 0;
  while (position < css.size()) {
    if (css[position] == '/' && position + 1 < css.size() &&
        css[position + 1] == '*') {
      const size_t end = css.find("*/", position + 2);
      position = end == std::string_view::npos ? css.size() : end + 2;
      continue;
    }
    if (css[position] == '"' || css[position] == '\'') {
      skipCssString(css, position);
      continue;
    }
    if (css[position] == '@' &&
        matchesCssKeyword(css, position + 1, "import")) {
      size_t cursor = position + 7;
      skipCssSpaceAndComments(css, cursor);
      std::string target;
      if (cursor < css.size() &&
          (css[cursor] == '"' || css[cursor] == '\'')) {
        if (parseCssString(css, cursor, target) && !target.empty()) {
          targets.push_back(std::move(target));
          position = cursor;
          continue;
        }
      } else if (matchesCssKeyword(css, cursor, "url")) {
        size_t call = cursor + 3;
        if (parseCssUrlCall(css, call, target)) {
          targets.push_back(std::move(target));
          position = call;
          continue;
        }
      }
      ++position;
      continue;
    }
    if ((css[position] == 'u' || css[position] == 'U') &&
        (position == 0 || !isCssIdentChar(css[position - 1])) &&
        matchesCssKeyword(css, position, "url")) {
      size_t call = position + 3;
      std::string target;
      if (parseCssUrlCall(css, call, target)) {
        targets.push_back(std::move(target));
        position = call;
        continue;
      }
    }
    ++position;
  }
  return targets;
}

// Missing CSS references are errors. Unreadable stylesheets are warnings.
void checkStaticStylesheets(const std::filesystem::path &staticDirectory,
                            const std::vector<std::string> &staticPaths,
                            const std::set<std::string> &outputPaths,
                            std::vector<LinkCheckResult> &broken,
                            std::vector<AuditWarning> &warnings) {
  if (staticDirectory.empty()) {
    return;
  }
  const PathSuggester suggester{outputPaths};
  for (const std::string &cssPath : staticPaths) {
    std::string extension =
        std::filesystem::path{cssPath}.extension().string();
    for (char &character : extension) {
      character = lowerAscii(character);
    }
    if (extension != ".css") {
      continue;
    }

    const std::filesystem::path source = staticDirectory / cssPath;
    std::FILE *file = std::fopen(source.string().c_str(), "rb");
    if (file == nullptr) {
      warnings.push_back(
          AuditWarning{.source = cssPath,
                       .message = "can't read file: " +
                                  std::string{std::strerror(errno)},
                       .hint = "check the file permissions or remove the file"});
      continue;
    }
    std::string css;
    char buffer[4096];
    errno = 0;
    while (const size_t count = std::fread(buffer, 1, sizeof buffer, file)) {
      css.append(buffer, count);
    }
    const bool readFailed = std::ferror(file) != 0;
    const int readError = errno;
    std::fclose(file);
    if (readFailed) {
      warnings.push_back(
          AuditWarning{.source = cssPath,
                       .message = "can't read file: " +
                                  std::string{std::strerror(readError)},
                       .hint = "check the file permissions or remove the file"});
      continue;
    }

    const std::filesystem::path base = pageBaseDirectory(cssPath);
    for (const std::string &target : extractCssTargets(css)) {
      if (!isInternalLink(target)) {
        continue;
      }
      reportIfBroken(cssPath, target, base, outputPaths, suggester, broken,
                     false);
    }
  }
}

} // namespace

std::vector<LinkCheckResult>
checkInternalLinks(const SiteConfig &site,
                   const std::filesystem::path &proseDirectory,
                   const std::set<std::string> &pagePaths) {
  prose::Cache proseCache;
  return checkInternalLinks(site, proseDirectory, pagePaths, proseCache);
}

std::vector<LinkCheckResult>
checkInternalLinks(const SiteConfig &site,
                   const std::filesystem::path &proseDirectory,
                   const std::set<std::string> &pagePaths,
                   prose::Cache &proseCache) {
  std::vector<LinkCheckResult> broken;
  const PathSuggester suggester{pagePaths};

  for (const NavLink &link : site.nav) {
    if (isInternalLink(link.href)) {
      reportIfBroken("nav", link.href, ".", pagePaths, suggester, broken);
    }
  }

  for (const Page &page : site.pages) {
    const std::filesystem::path base = pageBaseDirectory(page.path);
    for (const Element &element : page.elements) {
      checkElementLinks(element, page.path, base, proseDirectory, proseCache,
                        pagePaths, suggester, broken);
    }
    for (const auto &slotElements : page.slots | std::views::values) {
      for (const Element &element : slotElements) {
        checkElementLinks(element, page.path, base, proseDirectory, proseCache,
                          pagePaths, suggester, broken);
      }
    }
    for (const auto &slotElements : site.slots | std::views::values) {
      for (const Element &element : slotElements) {
        checkElementLinks(element, page.path, base, proseDirectory, proseCache,
                          pagePaths, suggester, broken);
      }
    }
  }
  return broken;
}

RenderedLinkContext makeRenderedLinkContext(
    const SiteConfig &site, const SiteGraph &graph,
    const std::vector<std::string> &staticPaths) {
  RenderedLinkContext context;
  context.outputPaths = graph.outputPaths();
  for (const std::string &path : staticPaths) {
    context.outputPaths.insert(comparisonPath(path));
  }
  for (const NavLink &link : site.nav) {
    if (!isInternalLink(link.href)) {
      continue;
    }
    const std::string path{linkPath(link.href)};
    if (path.empty()) {
      continue;
    }
    const std::expected<std::string, BuildError> decoded = decodeUrlPath(path);
    if (!decoded) {
      continue;
    }
    const std::optional<std::string> resolved =
        resolveInternalTarget(*decoded, ".");
    if (resolved) {
      context.navTargets.insert(*resolved);
    }
  }
  return context;
}

void checkRenderedPageLinks(const RenderedPage &page,
                            const RenderedLinkContext &context,
                            std::vector<LinkCheckResult> &broken) {
  const PathSuggester suggester{context.outputPaths};
  const std::string pagePath = page.path.generic_string();
  const std::filesystem::path base = pageBaseDirectory(pagePath);
  for (const std::string &target : extractHtmlTargets(page.html)) {
    if (!isInternalLink(target)) {
      continue;
    }
    const std::string path{linkPath(target)};
    if (path.empty()) {
      continue;
    }
    const std::expected<std::string, BuildError> decoded = decodeUrlPath(path);
    if (!decoded) {
      broken.push_back(
          {pagePath, target,
           "the link target contains an invalid percent escape"});
      continue;
    }
    const std::optional<std::string> resolved =
        resolveInternalTarget(*decoded, base);
    if (!resolved) {
      broken.push_back({pagePath, target, "the link escapes the site root"});
      continue;
    }
    if (context.navTargets.contains(*resolved)) {
      continue;
    }
    std::string checked = *resolved;
    if (checked.empty()) {
      checked = "index.html";
    }
    if (context.outputPaths.contains(checked) ||
        context.outputPaths.contains(checked + "/index.html")) {
      continue;
    }
    broken.push_back(
        {pagePath, target, brokenLinkHint(target, checked, suggester)});
  }
}

std::vector<MetadataWarning> checkMetadata(const SiteConfig &site) {
  std::vector<MetadataWarning> warnings;

  for (const Page &page : site.pages) {
    // Standalone pages own their metadata. Collection entries are validated
    // at parse time, while taxonomy and pagination pages generate their
    // metadata from config.
    if (page.kind == PageKind::Standalone) {
      if (page.description.empty()) {
        warnings.push_back(
            {page.path, "description", "Page has no description",
             Severity::Warning, "add description: to the page config"});
      }
      if (page.date.empty()) {
        warnings.push_back(
            {page.path, "date", "Page has no date", Severity::Warning,
             "add date: YYYY-MM-DD"});
      }
    }

    if (!page.date.empty() && !isValidIsoDate(page.date)) {
      warnings.push_back(
          {page.path, "date",
           "Page date '" + page.date +
               "' is not a valid ISO 8601 date (YYYY-MM-DD)",
           Severity::Error, "use an ISO 8601 date such as 2026-01-31"});
    }
  }

  return warnings;
}

namespace {

struct TemplateReference {
  std::string snippet;
  size_t byteOffset{0};
};

// Generator-injected structural names are exempt from unused reporting.
const std::set<std::string> &plumbingNames() {
  static const std::set<std::string> names{
      "href",
      "text",
      "prose",
      "name",
      std::string{injectedSiteName},
      std::string{injectedTitle},
      std::string{injectedDate},
      std::string{injectedDescription},
      std::string{injectedLanguage},
      std::string{injectedSiteUrl},
      std::string{injectedRootPrefix},
      std::string{injectedCanonicalUrl},
      std::string{injectedSlug},
      std::string{injectedCollection},
      std::string{injectedSummary},
      std::string{injectedAuthor},
      std::string{injectedDateIso},
      std::string{injectedDateDisplay},
      std::string{injectedPageKind},
      "url",
      "path",
      std::string{injectedTaxonomy},
      std::string{injectedTerm},
      std::string{injectedTermSlug},
      std::string{injectedTermUrl},
      std::string{injectedPageNumber},
      std::string{injectedTotalPages},
      std::string{injectedPrevPageUrl},
      std::string{injectedNextPageUrl},
      std::string{injectedFirstPageUrl},
      std::string{injectedLastPageUrl},
      std::string{injectedPrevPostUrl},
      std::string{injectedPrevPostTitle},
      std::string{injectedNextPostUrl},
      std::string{injectedNextPostTitle},
      std::string{injectedSharedTagCount},
      "entries",
      "related"};
  return names;
}

struct TemplateReferences {
  std::map<std::string, TemplateReference> values;
  std::map<std::string, TemplateReference> slots;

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
      if (!node.elseChildren.empty()) {
        collect(node.elseChildren, snippet);
      }
    }
  }
};

struct ElementNames {
  std::set<std::string> provided;
  std::set<std::string> providedSlots;
  bool hasProseSource = false;
  bool hasNamedEntry = false;

  void collect(const Element &element) {
    visitElementTree(element, [this](const Element &current) {
      for (const auto &entry : current.values) {
        provided.insert(entry.first);
      }
      for (const auto &[slotName, slotElements] : current.slots) {
        static_cast<void>(slotElements);
        providedSlots.insert(slotName);
      }
      if (current.lists) {
        for (const auto &[listName, entries] : *current.lists) {
          provided.insert(listName);
          for (const ListEntry &entry : entries) {
            for (const auto &dataEntry : entry.data) {
              provided.insert(dataEntry.first);
            }
            if (!entry.name.empty()) {
              hasNamedEntry = true;
            }
          }
        }
      }
      if (current.from) {
        hasProseSource = true;
      }
    });
  }
};

// One-based {line, column}, or {0, 0} when the snippet source is unknown.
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

void addMissing(std::vector<s3g::SoundnessWarning> &warnings,
                const s3g::SnippetSet &snippets, const std::string &snippet,
                size_t byteOffset, const std::string &name, bool isSlot,
                Severity severity, const std::string &pagePath) {
  const auto [line, column] = snippetCoordinates(snippets, snippet, byteOffset);
  warnings.push_back(SoundnessWarning{snippet, line,    column, name, true,
                                      isSlot,   severity, "in '" + pagePath +
                                                             "'"});
}

TemplateReferences collectTemplateReferences(const SnippetSet &snippets) {
  TemplateReferences references;
  for (const auto &[name, nodes] : snippets.nodes) {
    references.collect(nodes, name);
  }
  return references;
}

ElementNames collectProvidedNames(const SiteConfig &site) {
  ElementNames names;
  const std::set<std::string> injected = generatorProvidedValues(site);
  names.provided.insert(injected.begin(), injected.end());

  names.providedSlots.insert(std::string{reservedBodySlot});
  if (!site.nav.empty()) {
    names.provided.insert("nav");
  }
  for (const Collection &collection : site.collections) {
    names.provided.insert(collection.name);
  }
  if (std::ranges::any_of(site.pages, [](const Page &page) {
        return !page.tags.empty();
      })) {
    names.provided.insert("tags");
  }
  if (!site.taxonomies.empty()) {
    names.provided.insert("entries");
  }
  if (std::ranges::any_of(site.pages, [](const Page &page) {
        return page.kind == PageKind::CollectionEntry;
      })) {
    names.provided.insert("related");
  }
  for (const auto &[slotName, slotElements] : site.slots) {
    names.providedSlots.insert(slotName);
    for (const Element &element : slotElements) {
      names.collect(element);
    }
  }
  for (const Page &page : site.pages) {
    // Custom page fields count as provided at page scope; an unreferenced one
    // still warns, so a typo like 'titel:' remains a finding.
    for (const auto &entry : page.values) {
      names.provided.insert(entry.first);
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
  return names;
}

void collectMissingReferences(
    const SiteConfig &site, const SnippetSet &snippets,
    const std::vector<std::vector<tpl::ResolutionEvent>> &events,
    const ElementNames &names, std::vector<SoundnessWarning> &warnings) {
  // Events are per-page and parallel to site.pages, keeping the "in '<page>'"
  // hint and finding order aligned with page order.
  for (size_t index = 0; index < events.size() && index < site.pages.size();
       ++index) {
    const Page &page = site.pages[index];
    std::set<std::pair<std::string, size_t>> seen;
    for (const tpl::ResolutionEvent &event : events[index]) {
      if (event.resolved) {
        continue;
      }
      // Optional generated values are provided only on their page kind; a
      // shared layout may safely guard them with {{#when}} elsewhere.
      if (std::ranges::find(optionalGeneratedValues, event.name) !=
          optionalGeneratedValues.end()) {
        continue;
      }
      if (event.name == "entries" && page.kind == PageKind::TaxonomyTerm) {
        continue;
      }
      if (event.name == "related" && page.kind == PageKind::CollectionEntry) {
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
      Severity severity = Severity::Warning;
      if (event.kind == tpl::Node::Kind::Value ||
          (event.kind == tpl::Node::Kind::Slot && event.name == "body")) {
        severity = Severity::Error;
      }
      addMissing(warnings, snippets, event.snippet, event.byteOffset,
                 event.name, event.kind == tpl::Node::Kind::Slot, severity,
                 page.path);
    }
  }
}

void collectUnusedReferences(const ElementNames &names,
                             const TemplateReferences &references,
                             std::vector<SoundnessWarning> &warnings) {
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
}

} // namespace

// Missing references come from the renderer's resolution log; unused provided
// values and slots stay a site-wide static scan of config against snippets.
std::vector<SoundnessWarning> checkTemplateSoundnessImpl(
    const SiteConfig &site, const SnippetSet &snippets,
    const std::vector<std::vector<tpl::ResolutionEvent>> &events) {
  const TemplateReferences references = collectTemplateReferences(snippets);
  const ElementNames names = collectProvidedNames(site);
  std::vector<SoundnessWarning> warnings;
  collectMissingReferences(site, snippets, events, names, warnings);
  collectUnusedReferences(names, references, warnings);

  for (SoundnessWarning &warning : warnings) {
    if (warning.missing) {
      const std::string remediation =
          warning.isSlot
              ? "define the slot or remove the {{slot " + warning.name +
                    "}} reference"
              : "add the value or guard it with {{#when " + warning.name + "}}";
      if (warning.hint.empty()) {
        warning.hint = remediation;
      } else {
        warning.hint += "; " + remediation;
      }
    } else if (warning.hint.empty()) {
      warning.hint =
          warning.isSlot
              ? "remove it or reference it with {{slot " + warning.name + "}}"
              : "remove it or reference it from the snippet";
    }
  }
  return warnings;
}

// Renders site once so renderer records which references resolved; unused
// provided values stay a site-wide pass. Fails when frame tree can't be built
// or the render fails.
std::expected<std::vector<SoundnessWarning>, BuildError>
checkTemplateSoundness(const SiteConfig &site, const SnippetSet &snippets,
                       const std::filesystem::path &proseDirectory) {
  const SiteGraph graph{site};
  prose::Cache proseCache;
  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(site, proseDirectory, graph, proseCache, snippets);
  if (!frames) {
    return std::unexpected(wrapError(frames, "soundness"));
  }
  const std::expected<RenderResult, BuildError> rendered =
      renderSite(site, snippets, *frames, false);
  if (!rendered) {
    return std::unexpected(wrapError(rendered, "soundness"));
  }
  return checkTemplateSoundnessImpl(site, snippets, rendered->events);
}

std::vector<std::string>
findOrphanProse(const SiteGraph &graph,
                const std::filesystem::path &proseDirectory) {
  const std::set<std::string> &referenced = graph.referencedProse();

  std::error_code ec;
  if (!std::filesystem::is_directory(proseDirectory, ec) || ec) {
    return {};
  }

  std::vector<std::string> orphans;
  for (std::filesystem::recursive_directory_iterator iterator(proseDirectory,
                                                              ec),
       end;
       iterator != end; iterator.increment(ec)) {
    if (ec) {
      break;
    }
    std::error_code fileEc;
    if (!iterator->is_regular_file(fileEc) || fileEc) {
      continue;
    }
    const std::filesystem::path relative =
        std::filesystem::relative(iterator->path(), proseDirectory, fileEc);
    if (fileEc) {
      continue;
    }
    const std::string path = relative.lexically_normal().generic_string();
    if (!referenced.contains(path)) {
      orphans.push_back(path);
    }
  }
  std::ranges::sort(orphans);
  return orphans;
}

AuditReport
runAudit(const SiteConfig &site, const SnippetSet &snippets,
         const std::filesystem::path &proseDirectory,
         const std::vector<std::vector<tpl::ResolutionEvent>> &events,
         const SiteGraph &graph) {
  prose::Cache proseCache;
  return runAudit(site, snippets, proseDirectory, events, graph, proseCache);
}

AuditReport
runAudit(const SiteConfig &site, const SnippetSet &snippets,
         const std::filesystem::path &proseDirectory,
         const std::vector<std::vector<tpl::ResolutionEvent>> &events,
         const SiteGraph &graph, prose::Cache &proseCache,
         const std::vector<std::string> &staticPaths,
         const std::vector<LinkCheckResult> &renderedLinks,
         const std::filesystem::path &staticDirectory) {
  AuditReport report;

  std::set<std::string> outputPaths = graph.outputPaths();
  for (const std::string &path : staticPaths) {
    outputPaths.insert(comparisonPath(path));
  }

  report.brokenLinks =
      checkInternalLinks(site, proseDirectory, outputPaths, proseCache);

  report.brokenLinks.insert(report.brokenLinks.end(), renderedLinks.begin(),
                            renderedLinks.end());
  checkStaticStylesheets(staticDirectory, staticPaths, outputPaths,
                         report.brokenLinks, report.warnings);

  std::ranges::sort(report.brokenLinks,
                    [](const LinkCheckResult &left,
                       const LinkCheckResult &right) {
                      if (left.sourcePage != right.sourcePage) {
                        return left.sourcePage < right.sourcePage;
                      }
                      return left.linkTarget < right.linkTarget;
                    });
  report.brokenLinks.erase(
      std::unique(report.brokenLinks.begin(), report.brokenLinks.end(),
                  [](const LinkCheckResult &left,
                     const LinkCheckResult &right) {
                    return left.sourcePage == right.sourcePage &&
                           left.linkTarget == right.linkTarget;
                  }),
      report.brokenLinks.end());
  for (LinkCheckResult &link : report.brokenLinks) {
    if (link.hint.empty()) {
      link.hint = "check the path or add a page/static file at '" +
                  link.linkTarget + "'";
    }
  }

  report.metadataWarnings = checkMetadata(site);
  report.soundnessWarnings = checkTemplateSoundnessImpl(site, snippets, events);
  report.orphanProse = findOrphanProse(graph, proseDirectory);
  report.outputErrors = validateWebOutputs(site, graph);

  return report;
}

std::expected<AuditReport, BuildError>
runDoctor(const SiteConfig &site, const SnippetSet &snippets,
          const std::filesystem::path &proseDirectory,
          const SiteGraph &graph, const std::vector<std::string> &staticPaths,
          const std::filesystem::path &staticDirectory) {
  // One frame build serves both rendering and the soundness pass, so prose
  // is parsed exactly once; the render itself records the resolution log.
  prose::Cache proseCache;
  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(site, proseDirectory, graph, proseCache, snippets);
  if (!frames) {
    return std::unexpected(wrapError(frames, "render failed"));
  }

  const RenderedLinkContext linkContext =
      makeRenderedLinkContext(site, graph, staticPaths);
  std::vector<LinkCheckResult> renderedLinks;
  const RenderedPageVisitor visitor =
      [&linkContext, &renderedLinks](const RenderedPage &page) {
        checkRenderedPageLinks(page, linkContext, renderedLinks);
      };

  const std::expected<RenderResult, BuildError> rendered =
      renderSite(site, snippets, *frames, false, visitor);
  if (!rendered) {
    return std::unexpected(wrapError(rendered, "render failed"));
  }

  return runAudit(site, snippets, proseDirectory, rendered->events, graph,
                  proseCache, staticPaths, renderedLinks, staticDirectory);
}

} // namespace s3g
