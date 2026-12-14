// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "output/static.hpp"
#include <algorithm>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace s3g {

std::expected<std::vector<std::string>, BuildError>
listStaticFiles(const std::filesystem::path &sourceDirectory) {
  std::error_code ec;
  if (!std::filesystem::exists(sourceDirectory, ec)) {
    if (ec) {
      return std::unexpected(
          BuildError{"error while checking static directory " +
                     sourceDirectory.string() + ": " + ec.message()});
    }
    return std::vector<std::string>{};
  }
  if (!std::filesystem::is_directory(sourceDirectory, ec) || ec) {
    return std::unexpected(BuildError{"static path '" +
                                      sourceDirectory.string() +
                                      "' is not a directory"});
  }

  std::vector<std::string> paths;
  for (std::filesystem::recursive_directory_iterator iterator(sourceDirectory,
                                                              ec),
       end;
       iterator != end; iterator.increment(ec)) {
    if (ec) {
      return std::unexpected(BuildError{"failed to scan static directory " +
                                        sourceDirectory.string() + ": " +
                                        ec.message()});
    }
    std::error_code fileEc;
    if (!iterator->is_regular_file(fileEc) || fileEc) {
      continue;
    }
    const std::filesystem::path relative =
        std::filesystem::relative(iterator->path(), sourceDirectory, fileEc);
    if (fileEc) {
      return std::unexpected(
          BuildError{"failed to resolve static path " +
                     iterator->path().string() + ": " + fileEc.message()});
    }
    paths.push_back(relative.lexically_normal().generic_string());
  }
  std::ranges::sort(paths);
  return paths;
}

std::expected<std::vector<std::string>, BuildError>
copyStatic(const std::filesystem::path &sourceDirectory,
           const std::filesystem::path &outputDirectory) {
  const std::expected<std::vector<std::string>, BuildError> paths =
      listStaticFiles(sourceDirectory);
  if (!paths) {
    return std::unexpected(paths.error());
  }
  return copyStatic(sourceDirectory, outputDirectory, *paths);
}

std::expected<std::vector<std::string>, BuildError>
copyStatic(const std::filesystem::path &sourceDirectory,
           const std::filesystem::path &outputDirectory,
           const std::vector<std::string> &paths) {
  for (const std::string &relative : paths) {
    const std::filesystem::path destination = outputDirectory / relative;
    const std::filesystem::path parent = destination.parent_path();
    std::error_code ec;
    if (!parent.empty()) {
      std::filesystem::create_directories(parent, ec);
      if (ec) {
        return std::unexpected(BuildError{"can't create directory for " +
                                          destination.string() + ": " +
                                          ec.message()});
      }
    }
    std::filesystem::copy_file(sourceDirectory / relative, destination,
                               std::filesystem::copy_options::overwrite_existing,
                               ec);
    if (ec) {
      return std::unexpected(BuildError{"failed to copy static file '" +
                                        relative + "': " + ec.message()});
    }
  }
  return paths;
}

} // namespace s3g
