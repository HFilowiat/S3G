// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <vector>

std::expected<std::vector<std::filesystem::path>, std::string>
findHtmlFiles(const std::filesystem::path &templatesDirectory);
