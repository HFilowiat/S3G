// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "core/filesystem.hpp"
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace s3g {

std::string comparisonPath(std::string_view path) {
  return std::filesystem::path{std::string{path}}
      .lexically_normal()
      .generic_string();
}

std::expected<void, BuildError>
validateRelativePath(std::string_view path, std::string_view fieldName) {
  if (path.empty()) {
    return std::unexpected(BuildError{std::string{fieldName} +
                                      " must not be empty"});
  }
  const std::filesystem::path candidate{std::string{path}};
  if (candidate.is_absolute()) {
    return std::unexpected(BuildError{std::string{fieldName} +
                                      " must be relative"});
  }
  for (const std::filesystem::path &component : candidate) {
    if (component == "..") {
      return std::unexpected(BuildError{std::string{fieldName} +
                                        " must not contain '..'"});
    }
  }
  return {};
}

std::expected<void, BuildError>
validateOutputPath(std::string_view path, std::string_view fieldName) {
  const std::expected<void, BuildError> relative =
      validateRelativePath(path, fieldName);
  if (!relative) {
    return relative;
  }
  const std::string extension =
      std::filesystem::path{std::string{path}}.extension().string();
  if (extension != ".html" && extension != ".htm") {
    return std::unexpected(BuildError{std::string{fieldName} + " '" +
                                      std::string{path} +
                                      "' must end in .html or .htm"});
  }
  return {};
}

std::expected<void, BuildError>
validateXmlOutputPath(std::string_view path, std::string_view fieldName) {
  const std::expected<void, BuildError> relative =
      validateRelativePath(path, fieldName);
  if (!relative) {
    return relative;
  }
  if (std::filesystem::path{std::string{path}}.extension() != ".xml") {
    return std::unexpected(BuildError{std::string{fieldName} +
                                      " must end in .xml"});
  }
  return {};
}

std::expected<bool, BuildError> pathExists(std::string_view pathToCheck) {
  std::error_code ec;
  const bool exists = std::filesystem::exists(pathToCheck, ec);
  if (ec) {
    return std::unexpected(BuildError{ec.message()});
  }
  return exists;
}

std::expected<void, BuildError>
writeFileAtomic(const std::filesystem::path &path, std::string_view content) {
  std::error_code ec;
  const std::filesystem::path parent = path.parent_path();
  if (!parent.empty()) {
    std::filesystem::create_directories(parent, ec);
    if (ec) {
      return std::unexpected(BuildError{"can't create directory for " +
                                        path.string() + ": " + ec.message()});
    }
  }

  const std::filesystem::path temporary = path.string() + ".tmp";
  {
    std::ofstream stream(temporary, std::ios::binary);
    if (!stream) {
      return std::unexpected(
          BuildError{"can't open " + temporary.string() + " for writing"});
    }
    stream.write(content.data(), static_cast<std::streamsize>(content.size()));
    if (!stream) {
      return std::unexpected(
          BuildError{"failed writing " + temporary.string()});
    }
  }

#ifdef _WIN32
  if (std::filesystem::exists(path, ec) && !ec) {
    if (!std::filesystem::remove(path, ec)) {
      std::error_code removeEc;
      std::filesystem::remove(temporary, removeEc);
      return std::unexpected(BuildError{"can't replace existing file at " +
                                        path.string() + ": " + ec.message()});
    }
  }
#endif

  std::filesystem::rename(temporary, path, ec);
  if (ec) {
    std::error_code removeEc;
    std::filesystem::remove(temporary, removeEc);
    return std::unexpected(BuildError{"can't put file in place at " +
                                      path.string() + ": " + ec.message()});
  }
  return {};
}

} // namespace s3g
