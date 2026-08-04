#pragma once

#include <filesystem>
#include <vector>

std::vector<std::filesystem::path>
findHtmlFiles(const std::filesystem::path &templatesDirectory);
