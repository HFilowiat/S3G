#pragma once
#include "yaml.hpp"
#include <filesystem>
#include <vector>

bool generateSite(const SiteConfig &site,
                  const std::vector<std::filesystem::path> &htmlTemplates,
                  const std::filesystem::path &outputDirectory);
