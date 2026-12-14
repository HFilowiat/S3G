// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#pragma once

#include "core/build_error.hpp"
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace s3g {

/// @brief Lists every regular file below the static directory as a
/// site-relative, forward-slash path. The result is sorted so manifests are
/// deterministic. A missing source directory produces an empty list.
/// @param sourceDirectory Directory to inspect.
/// @return Relative file paths, or the reason the directory cannot be read.
std::expected<std::vector<std::string>, BuildError>
listStaticFiles(const std::filesystem::path &sourceDirectory);

/// @brief Copies the static assets directory into the output directory and
/// reports every copied site-relative path.
/// @param sourceDirectory Directory to copy from.
/// @param outputDirectory Destination directory (created when needed).
/// @return Copied paths sorted deterministically, or the failure reason.
std::expected<std::vector<std::string>, BuildError>
copyStatic(const std::filesystem::path &sourceDirectory,
           const std::filesystem::path &outputDirectory);

/// @brief Copies a previously listed set of static files into the output
/// directory. Callers use this after validating the same paths for collisions,
/// so the set being checked is exactly the set being copied.
/// @param sourceDirectory Directory to copy from.
/// @param outputDirectory Destination directory (created when needed).
/// @param paths Site-relative paths returned by listStaticFiles.
/// @return Copied paths, or the failure reason.
std::expected<std::vector<std::string>, BuildError>
copyStatic(const std::filesystem::path &sourceDirectory,
           const std::filesystem::path &outputDirectory,
           const std::vector<std::string> &paths);

} // namespace s3g
