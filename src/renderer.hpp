// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Fifrok
#pragma once
#include "yaml.hpp"
#include <filesystem>
#include <string>
#include <vector>

std::expected<void, std::string>
generateSite(const SiteConfig &site,
             const std::vector<std::filesystem::path> &htmlTemplates,
             const std::filesystem::path &outputDirectory);

std::expected<void, std::string>
copyStatic(const std::filesystem::path &sourceDirectory,
           const std::filesystem::path &outputDirectory);
