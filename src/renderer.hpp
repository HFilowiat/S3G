// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Fifrok
#pragma once
#include "yaml.hpp"
#include <filesystem>
#include <vector>

bool generateSite(const SiteConfig &site,
                  const std::vector<std::filesystem::path> &htmlTemplates,
                  const std::filesystem::path &outputDirectory);

bool copyStatic(const std::filesystem::path &sourceDirectory,
                const std::filesystem::path &outputDirectory);
