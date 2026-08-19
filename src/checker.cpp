// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "checker.hpp"
#include "prose.hpp"
#include "renderer.hpp"
#include <expected>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <set>
#include <string>
#include <vector>

std::vector<LinkCheckResult> checkInternalLinks(const SiteConfig &site) {
  std::vector<LinkCheckResult> broken;
  std::set<std::string> pagePaths;

  for (const Page &page : site.pages) {
    pagePaths.insert(page.path);
  }

  for (const NavLink &link : site.nav) {
    if (!pagePaths.contains(link.href)) {
      broken.push_back({"nav", link.href});
    }
  }

  // Check element values that look like internal links
  // NOTE: Nested loop in a nested loop... Should still be good enough for what
  // this project is meant to do but:
  // TODO:: find a way to check for links that doesn't involve a double nested
  // loop
  for (const Page &page : site.pages) {
    for (const Element &element : page.elements) {
      for (const auto &[key, value] : element.values) {
        if ((value.ends_with(".html") || value.ends_with(".htm")) &&
            !value.starts_with("http") && !value.starts_with("/")) {
          if (!pagePaths.contains(value)) {
            broken.push_back({page.path, value});
          }
        }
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
    }
  }

  return warnings;
}

namespace {

void extractLinks(const prose::Node &node, std::string &currentFile,
                  std::vector<LinkCheckResult> &results) {
  if (node.kind == prose::NodeKind::Link) {
    const std::string &href = node.data;
    if (!href.empty() && !href.starts_with("http") && !href.starts_with("/") &&
        !href.starts_with("#")) {
      results.push_back({currentFile, href});
    }
  }
  for (const prose::Node &child : node.children) {
    extractLinks(child, currentFile, results);
  }
}

} // namespace

std::vector<LinkCheckResult>
checkProseLinks(const SiteConfig &site,
                const std::filesystem::path &proseDirectory) {
  std::vector<LinkCheckResult> results;

  std::set<std::string> pagePaths;
  for (const Page &page : site.pages) {
    pagePaths.insert(page.path);
  }

  std::error_code ec;
  for (const std::filesystem::directory_entry &entry :
       std::filesystem::directory_iterator(proseDirectory, ec)) {
    if (!entry.is_regular_file()) {
      continue;
    }
    const prose::Format fmt = prose::detectFormat(entry.path());
    if (fmt == prose::Format::Unknown) {
      continue;
    }

    const std::expected<prose::Node, std::string> parsed =
        prose::parseFile(entry.path());
    if (!parsed) {
      continue;
    }

    std::string fileName = entry.path().string();
    extractLinks(*parsed, fileName, results);
  }

  std::vector<LinkCheckResult> broken;
  for (const LinkCheckResult &link : results) {
    if (!pagePaths.contains(link.linkTarget)) {
      broken.push_back(link);
    }
  }
  return broken;
}

// doctor

namespace {

std::vector<std::string> checkHeadingHierarchy(const std::string &html,
                                               const std::string &pagePath) {
  std::vector<std::string> issues;
  static const std::regex headingRegex("<h([1-6])");
  std::sregex_iterator begin =
      std::sregex_iterator(html.begin(), html.end(), headingRegex);
  std::sregex_iterator end = std::sregex_iterator();

  int lastLevel = 0;
  for (std::sregex_iterator it = begin; it != end; ++it) {
    int level = std::stoi((*it)[1].str());
    if (lastLevel > 0 && level > lastLevel + 1) {
      issues.push_back(pagePath + ": heading level skipped (h" +
                       std::to_string(lastLevel) + " h" +
                       std::to_string(level) + ")");
    }
    lastLevel = level;
  }
  return issues;
}

std::vector<std::string> checkMissingAlt(const std::string &html,
                                         const std::string &pagePath) {
  std::vector<std::string> issues;
  static const std::regex imgRegex("<img\\s[^>]*>");
  auto begin = std::sregex_iterator(html.begin(), html.end(), imgRegex);
  auto end = std::sregex_iterator();

  for (auto it = begin; it != end; ++it) {
    std::string tag = (*it)[0].str();
    if (tag.find("alt=") == std::string::npos) {
      issues.push_back(pagePath + ": image missing alt attribute");
    }
  }

  return issues;
}

std::vector<std::string> checkEmptyLinks(const std::string &html,
                                         const std::string &pagePath) {
  std::vector<std::string> issues;
  static const std::regex linkRegex("<a\\s[^>]*>\\s*</a>");
  auto begin = std::sregex_iterator(html.begin(), html.end(), linkRegex);
  auto end = std::sregex_iterator();

  for (auto it = begin; it != end; ++it) {
    issues.push_back(pagePath + ": empty link text");
  }

  return issues;
}

} // namespace

/// @brief Runs a full site audit: renders pages, checks; links, metadata, and
/// basic accesibility.
/// @param site Parsed site config
/// @param htmlTemplates Full paths to the .html snippet templates
/// @param outputDirectory Root output output directory (temp directory created
/// inside)
/// @param proseDirectory Directory that contains prose files
/// @return DoctorReport on succes, or the failure reason
std::expected<DoctorReport, std::string>
runDoctor(const SiteConfig &site,
          const std::vector<std::filesystem::path> &htmlTemplates,
          const std::filesystem::path &proseDirectory) {
  DoctorReport report;

  std::filesystem::path tempDir =
      std::filesystem::temp_directory_path() / "s3g_doctor";
  const std::expected<void, std::string> rendered =
      generateSite(site, htmlTemplates, tempDir, proseDirectory,
                   /*writeOutput=*/true);
  if (!rendered) {
    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
    return std::unexpected("render failed: " + rendered.error());
  }

  report.brokenLinks = checkInternalLinks(site);
  const std::vector<LinkCheckResult> proseLinks =
      checkProseLinks(site, proseDirectory);
  report.brokenLinks.insert(report.brokenLinks.end(), proseLinks.begin(),
                            proseLinks.end());
  report.metadataWarnings = checkMetadata(site);

  for (const std::filesystem::path &tplPath : htmlTemplates) {
    const std::string name = tplPath.stem().string();
    if (name != "page") {
      continue;
    }
    std::ifstream tplStream(tplPath);
    if (!tplStream) {
      continue;
    }
    const std::string tplContent(
        std::istreambuf_iterator<char>(tplStream), {});

    if (site.jsonLd && tplContent.find("{{jsonLd}}") == std::string::npos) {
      report.accessibilityIssues.push_back(
          "page template missing {{jsonLd}} placeholder but jsonLd is enabled");
    }
    if (site.openGraph &&
        tplContent.find("{{openGraph}}") == std::string::npos) {
      report.accessibilityIssues.push_back(
          "page template missing {{openGraph}} placeholder but openGraph is "
          "enabled");
    }
    break;
  }

  for (const Page &page : site.pages) {
    const std::filesystem::path pageFile = tempDir / page.path;
    std::ifstream stream(pageFile);
    if (!stream) {
      continue;
    }
    const std::string html(std::istreambuf_iterator<char>(stream), {});

    auto headings = checkHeadingHierarchy(html, page.path);
    auto altIssues = checkMissingAlt(html, page.path);
    auto linkIssues = checkEmptyLinks(html, page.path);

    report.accessibilityIssues.insert(report.accessibilityIssues.end(),
                                      headings.begin(), headings.end());
    report.accessibilityIssues.insert(report.accessibilityIssues.end(),
                                      altIssues.begin(), altIssues.end());
    report.accessibilityIssues.insert(report.accessibilityIssues.end(),
                                      linkIssues.begin(), linkIssues.end());
  }

  std::error_code ec;
  std::filesystem::remove_all(tempDir, ec);

  report.linkErrorCount = static_cast<int>(report.brokenLinks.size());
  report.metadataWarningCount =
      static_cast<int>(report.metadataWarnings.size());
  report.accessibilityErrorCount =
      static_cast<int>(report.accessibilityIssues.size());

  return report;
}
