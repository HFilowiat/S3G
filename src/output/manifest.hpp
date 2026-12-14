// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "core/build_error.hpp"
#include <expected>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>

namespace s3g {

/// @brief Name of the build manifest at the output root.
inline constexpr std::string_view manifestFileName = ".s3g-manifest.json";

struct Manifest {
  int version{1};
  std::set<std::string> outputs;
};

/// @brief Normalizes a manifest path and rejects unsafe or non-normal forms.
/// @param path Site-relative output path.
/// @return The normalized path, or the reason it cannot be tracked.
std::expected<std::string, BuildError>
normalizeManifestPath(std::string_view path);

/// @brief Reads the previous build manifest. A missing manifest is an empty
/// manifest; an unreadable or malformed one is an error.
/// @param outputDirectory Output root.
/// @return The manifest, or the failure reason.
std::expected<Manifest, BuildError>
readManifest(const std::filesystem::path &outputDirectory);

/// @brief Atomically writes the build manifest. A failed write leaves the
/// previous manifest intact.
/// @param outputDirectory Output root.
/// @param manifest Manifest to write.
/// @return void on success, or the failure reason.
std::expected<void, BuildError>
writeManifest(const std::filesystem::path &outputDirectory,
              const Manifest &manifest);

/// @brief Deletes outputs recorded by the previous manifest but absent from
/// the current one, then prunes empty directories below the output root.
/// Unknown files are never touched, and symbolic links are never followed.
/// @param outputDirectory Output root.
/// @param previous Manifest from the preceding build.
/// @param current Manifest from this build.
/// @return void on success, or the failure reason.
std::expected<void, BuildError>
removeStaleOutputs(const std::filesystem::path &outputDirectory,
                   const Manifest &previous, const Manifest &current);

} // namespace s3g
