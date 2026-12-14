// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "core/build_error.hpp"
#include <expected>
#include <filesystem>
#include <vector>

namespace s3g {

/// @brief Writes a minimal, buildable starter site.
/// @param directory Destination directory.
/// @param force Whether to overwrite starter files that already exist.
/// @return Paths of the files written, or the failure reason.
std::expected<std::vector<std::filesystem::path>, BuildError>
createStarterSite(const std::filesystem::path &directory, bool force);

} // namespace s3g
