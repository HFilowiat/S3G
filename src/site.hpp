// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

struct NavLink {
  std::string text;
  std::string href;
};

struct ListEntry {
  std::string name;
  std::map<std::string, std::string> data;
};

struct Element {
  std::string snippet;
  std::map<std::string, std::string> values;
  std::optional<std::vector<Element>> items;
  std::optional<std::map<std::string, std::vector<ListEntry>>> lists;
  std::optional<std::string> from;
};

struct Page {
  std::string path;
  std::string title;
  std::string date;
  std::string description;
  std::vector<Element> elements;
};

struct SiteConfig {
  std::string title;
  std::string url;
  std::vector<NavLink> nav;
  std::vector<Page> pages;
  bool jsonLd{false};
  bool openGraph{false};
};

struct LinkCheckResult {
  std::string sourcePage;
  std::string linkTarget;
};

struct MetadataWarning {
  std::string page;
  std::string field;
  std::string message;
};

enum class IssueSeverity { Error, Warning, Info };

struct DoctorIssue {
  std::string file;
  size_t line{0};
  size_t column{0};
  std::string rule;
  IssueSeverity severity{IssueSeverity::Warning};
  std::string message;
};

struct DoctorReport {
  std::vector<LinkCheckResult> brokenLinks;
  std::vector<MetadataWarning> metadataWarnings;
  std::vector<DoctorIssue> accessibilityIssues;
  int linkErrorCount{0};
  int metadataWarningCount{0};
  int accessibilityErrorCount{0};
};
