// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "site.hpp"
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
