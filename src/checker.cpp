// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "checker.hpp"
#include "html_checker.hpp"
#include "prose.hpp"
#include "renderer.hpp"
#include <expected>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

std::set<std::string> buildPagePaths(const SiteConfig &site) {
  std::set<std::string> paths;
  for (const Page &page : site.pages) {
    paths.insert(page.path);
  }
  return paths;
}

std::vector<LinkCheckResult>
checkInternalLinks(const SiteConfig &site,
                   const std::set<std::string> &pagePaths) {
  std::vector<LinkCheckResult> broken;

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
checkProseLinks(const std::filesystem::path &proseDirectory,
                const std::set<std::string> &pagePaths) {
  std::vector<LinkCheckResult> results;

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

  const std::set<std::string> pagePaths = buildPagePaths(site);
  report.brokenLinks = checkInternalLinks(site, pagePaths);
  const std::vector<LinkCheckResult> proseLinks =
      checkProseLinks(proseDirectory, pagePaths);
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
          {tplPath.string(), 0, 0, "template-placeholder",
           IssueSeverity::Warning,
           "page template missing {{jsonLd}} placeholder but jsonLd is "
           "enabled"});
    }
    if (site.openGraph &&
        tplContent.find("{{openGraph}}") == std::string::npos) {
      report.accessibilityIssues.push_back(
          {tplPath.string(), 0, 0, "template-placeholder",
           IssueSeverity::Warning,
           "page template missing {{openGraph}} placeholder but openGraph is "
           "enabled"});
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

    auto a11yIssues = checkAccessibility(html, page.path);
    report.accessibilityIssues.insert(report.accessibilityIssues.end(),
                                      a11yIssues.begin(), a11yIssues.end());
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
