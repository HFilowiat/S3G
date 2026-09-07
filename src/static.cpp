// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "static.hpp"
#include <filesystem>
#include <system_error>

namespace s3g {

///@brief Copies the static assets directory directly into the output directory
///@param sourceDirectory Dir to copy from
///@param outputDirectory Dir to copy to (created by generateSite)
///@return Nothing on success, or the reason for failure
std::expected<void, BuildError>
copyStatic(const std::filesystem::path &sourceDirectory,
           const std::filesystem::path &outputDirectory) {
  std::error_code ec;

  if (!std::filesystem::exists(sourceDirectory, ec)) {
    if (ec) {
      return std::unexpected(
          BuildError{"error while checking static directory " +
                         sourceDirectory.string() + ": " + ec.message(),
                     {},
                     0,
                     0,
                     0});
    }
    return {};
  }

  const std::filesystem::copy_options options =
      std::filesystem::copy_options::recursive |
      std::filesystem::copy_options::overwrite_existing;

  std::filesystem::copy(sourceDirectory, outputDirectory, options, ec);

  if (ec) {
    return std::unexpected(BuildError{"failed to copy static files from " +
                                          sourceDirectory.string() + ": " +
                                          ec.message(),
                                      {},
                                      0,
                                      0,
                                      0});
  }

  return {};
}

} // namespace s3g
