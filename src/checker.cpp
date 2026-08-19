// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "checker.hpp"
#include "site.hpp"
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
        if (!pagePaths.contains(value)) {
          broken.push_back({page.path, value});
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
