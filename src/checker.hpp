// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "site.hpp"
#include <expected>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

std::vector<LinkCheckResult>
checkInternalLinks(const SiteConfig &site,
                   const std::set<std::string> &pagePaths);

std::vector<MetadataWarning> checkMetadata(const SiteConfig &site);

std::vector<LinkCheckResult>
checkProseLinks(const std::filesystem::path &proseDirectory,
                const std::set<std::string> &pagePaths);

std::set<std::string> buildPagePaths(const SiteConfig &site);

std::expected<DoctorReport, std::string>
runDoctor(const SiteConfig &site,
          const std::vector<std::filesystem::path> &htmlTemplates,
          const std::filesystem::path &proseDirectory);
