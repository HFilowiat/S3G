// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace s3g {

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
  std::optional<std::map<std::string, std::vector<ListEntry>>> lists;
  std::optional<std::string> from;
  std::map<std::string, std::vector<Element>> slots;
};

struct Page {
  std::string path;
  std::string title;
  std::string date;
  std::string description;
  std::map<std::string, std::string> values;
  std::map<std::string, std::vector<Element>> slots;
  std::vector<Element> elements;
};

struct SiteConfig {
  std::string title;
  std::string url;
  std::vector<NavLink> nav;
  std::vector<Page> pages;
  bool jsonLd{false};
  bool openGraph{false};
  std::map<std::string, std::vector<Element>> slots;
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

/// @brief One template soundness finding.
struct SoundnessWarning {
  std::string
      snippet{};      ///< Snippet stem, is empty for config-derived findings.
  size_t line{0};     ///< 0 when unknown.
  size_t column{0};   ///< 0 when unknown.
  std::string name{}; ///< Value or list name involved.
  bool missing{true}; ///< true when referenced but never provided.
  bool isSlot{false}; ///< Finding concerns a {{slot name}} structural slot.
  std::string hint{}; ///< Optional context appended by the place that
                      ///< reportered the error.
};

/// @brief Findings gathered once and shared by the build path and doctor.
struct AuditReport {
  std::vector<LinkCheckResult> brokenLinks;
  std::vector<MetadataWarning> metadataWarnings;
  std::vector<SoundnessWarning> soundnessWarnings;
};

struct DoctorReport {
  AuditReport audit; ///< Config/template findings from runAudit.
  std::vector<DoctorIssue> accessibilityIssues;
  int linkErrorCount{0};
  int metadataWarningCount{0};
  int accessibilityErrorCount{
      0}; ///< Only IssueSeverity::Error issues, any of those fail the build
  int accessibilityWarningCount{
      0}; ///< Warning and info issues, those don't cause the build to fail
};

} // namespace s3g
