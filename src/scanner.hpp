// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Fifrok
#pragma once

#include <filesystem>
#include <vector>

std::vector<std::filesystem::path>
findHtmlFiles(const std::filesystem::path &templatesDirectory);
