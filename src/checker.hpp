// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "site.hpp"
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

struct LinkCheckResult {
  std::string sourcePage;
  std::string linkTarget;
};
std::vector<LinkCheckResult> checkInternalLinks(const SiteConfig &site);

struct MetadataWarning {
  std::string page;
  std::string field;
  std::string message;
};
std::vector<MetadataWarning> checkMetadata(const SiteConfig &site);

std::vector<LinkCheckResult>
checkProseLinks(const SiteConfig &site,
                const std::filesystem::path &proseDirectory);

struct DoctorReport {
  std::vector<LinkCheckResult> brokenLinks;
  std::vector<MetadataWarning> metadataWarnings;
  std::vector<std::string> accessibilityIssues;
  int linkErrorCount{0};
  int metadataWarningCount{0};
  int accessibilityErrorCount{0};
};
std::expected<DoctorReport, std::string>
runDoctor(const SiteConfig &site,
          const std::vector<std::filesystem::path> &htmlTemplates,
          const std::filesystem::path &proseDirectory);
