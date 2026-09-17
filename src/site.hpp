// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include <array>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace s3g {

/// @brief Slot names the generator fills itself; user configs may not use
/// them. Kept in one place so yaml validation and the soundness pass agree.
inline constexpr std::string_view reservedBodySlot = "body";
inline constexpr std::array<std::string_view, 1> reservedSlots{
    reservedBodySlot};

/// @brief Value names the generator injects into every page frame. Shared by
/// the renderer (injection) and the soundness pass (what counts as provided)
/// so auditing can't drift from injection.
inline constexpr std::string_view injectedSiteName = "siteName";
inline constexpr std::string_view injectedTitle = "title";
inline constexpr std::string_view injectedDate = "date";
inline constexpr std::string_view injectedDescription = "description";
inline constexpr std::string_view injectedJsonLd = "jsonLd";
inline constexpr std::string_view injectedOpenGraph = "openGraph";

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

/// @brief Every value name the generator injects for a site, with
/// jsonLd/openGraph present only while their feature flag is on.
/// @param site Parsed site config.
/// @return The injected value names.
inline std::set<std::string> generatorProvidedValues(const SiteConfig &site) {
  std::set<std::string> names{
      std::string{injectedSiteName}, std::string{injectedTitle},
      std::string{injectedDate}, std::string{injectedDescription}};
  if (site.jsonLd) {
    names.insert(std::string{injectedJsonLd});
  }
  if (site.openGraph) {
    names.insert(std::string{injectedOpenGraph});
  }
  return names;
}

struct LinkCheckResult {
  std::string sourcePage;
  std::string linkTarget;
};

struct MetadataWarning {
  std::string page;
  std::string field;
  std::string message;
};

enum class IssueSeverity { Error, Warning };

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
