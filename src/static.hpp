// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Fifrok

#pragma once

#include <expected>
#include <filesystem>
#include <string>

std::expected<void, std::string>
copyStatic(const std::filesystem::path &sourceDirectory,
           const std::filesystem::path &outputDirectory);
