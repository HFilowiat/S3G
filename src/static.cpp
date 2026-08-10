// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Fifrok

#include "static.hpp"
#include <filesystem>
#include <system_error>

///@brief Copies the static assets directory directly into the output directory
///@param sourceDirectory Dir to copy from
///@param outputDirectory Dir to copy to (created by generateSite)
///@return true on success or when the source is absent, false on error;
std::expected<void, std::string>
copyStatic(const std::filesystem::path &sourceDirectory,
           const std::filesystem::path &outputDirectory) {
  std::error_code ec;

  if (!std::filesystem::exists(sourceDirectory, ec)) {
    if (ec) {
      return std::unexpected("error while checking static directory " +
                             sourceDirectory.string() + ": " + ec.message());
    }
    return {};
  }

  const std::filesystem::copy_options options =
      std::filesystem::copy_options::recursive |
      std::filesystem::copy_options::overwrite_existing;

  std::filesystem::copy(sourceDirectory, outputDirectory, options, ec);

  if (ec) {
    return std::unexpected("failed to copy static files from " +
                           sourceDirectory.string() + ": " + ec.message());
  }

  return {};
}
