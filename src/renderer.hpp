// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "site.hpp"
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

std::expected<void, std::string>
generateSite(const SiteConfig &site,
             const std::vector<std::filesystem::path> &htmlTemplates,
             const std::filesystem::path &outputDirectory,
             const std::filesystem::path &proseDirectory,
             bool writeOutput = true);
