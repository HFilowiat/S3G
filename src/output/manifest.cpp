// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "output/manifest.hpp"
#include "core/escape.hpp"
#include "core/filesystem.hpp"
#include <algorithm>
#include <filesystem>
#include <glaze/glaze.hpp>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace s3g {
namespace {

std::expected<std::string, BuildError>
validatedRelativePath(std::string_view path) {
  const std::expected<void, BuildError> relative =
      validateRelativePath(path, "manifest output path");
  if (!relative) {
    return std::unexpected(relative.error());
  }
  std::string normalized = comparisonPath(path);
  if (normalized.empty() || normalized == ".") {
    return std::unexpected(BuildError{"manifest output path is empty"});
  }
  if (normalized == manifestFileName) {
    return std::unexpected(BuildError{"the manifest is not a tracked output"});
  }
  return normalized;
}

std::filesystem::path manifestPath(
    const std::filesystem::path &outputDirectory) {
  return outputDirectory / std::string{manifestFileName};
}

std::string serializeManifest(const Manifest &manifest) {
  std::string text;
  text.reserve(64 + manifest.outputs.size() * 64);
  text += "{\n";
  text += "  \"version\": " + std::to_string(manifest.version) + ",\n";
  text += "  \"generator\": \"s3g\",\n";
  text += "  \"outputs\": [";
  bool first = true;
  for (const std::string &output : manifest.outputs) {
    if (!first) {
      text += ",";
    }
    first = false;
    text += "\n    \"" + detail::jsonEscape(output) + "\"";
  }
  if (!manifest.outputs.empty()) {
    text += "\n  ";
  }
  text += "]\n}\n";
  return text;
}

bool readStringArray(const glz::generic::object_t &object, std::string_view key,
                     std::vector<std::string> &out) {
  const auto found = object.find(key);
  if (found == object.end() || !found->second.is_array()) {
    return false;
  }
  for (const glz::generic &item : found->second.get<glz::generic::array_t>()) {
    if (!item.is_string()) {
      return false;
    }
    out.push_back(item.get<std::string>());
  }
  return true;
}

std::expected<void, BuildError>
removeOneStale(const std::filesystem::path &root,
               const std::string &relative) {
  std::filesystem::path current = root;
  const std::filesystem::path candidate{relative};
  std::error_code ec;

  // Refuse to traverse a symlinked directory. The final component may itself
  // be a symlink: removing it removes the link, never its target.
  for (auto component = candidate.begin(); component != candidate.end();
       ++component) {
    const auto next = std::next(component);
    current /= *component;
    if (next == candidate.end()) {
      break;
    }
    const std::filesystem::file_status status =
        std::filesystem::symlink_status(current, ec);
    if (ec) {
      if (ec == std::errc::no_such_file_or_directory) {
        ec.clear();
        return {};
      }
      return std::unexpected(BuildError{"can't inspect '" + current.string() +
                                        "': " + ec.message()});
    }
    if (std::filesystem::is_symlink(status)) {
      return std::unexpected(
          BuildError{"refusing to delete through symlink '" +
                     current.string() + "'"});
    }
  }

  const std::filesystem::file_status status =
      std::filesystem::symlink_status(current, ec);
  if (ec) {
    if (ec == std::errc::no_such_file_or_directory) {
      return {};
    }
    return std::unexpected(
        BuildError{"can't inspect '" + current.string() + "': " + ec.message()});
  }
  if (std::filesystem::is_directory(status)) {
    // Manifest entries are files. Never recurse into a directory.
    return {};
  }
  if (!std::filesystem::remove(current, ec) || ec) {
    return std::unexpected(BuildError{"can't remove stale output '" +
                                      current.string() + "': " +
                                      ec.message()});
  }
  return {};
}

std::expected<void, BuildError>
pruneEmptyParents(const std::filesystem::path &root,
                  const std::string &relative) {
  std::filesystem::path parent =
      (root / std::filesystem::path{relative}).parent_path();
  std::error_code ec;
  while (!parent.empty() && parent != root) {
    const std::filesystem::file_status status =
        std::filesystem::symlink_status(parent, ec);
    if (ec) {
      if (ec == std::errc::no_such_file_or_directory) {
        ec.clear();
        break;
      }
      return std::unexpected(
          BuildError{"can't inspect '" + parent.string() + "': " + ec.message()});
    }
    if (std::filesystem::is_symlink(status) ||
        !std::filesystem::is_directory(status)) {
      break;
    }
    if (!std::filesystem::is_empty(parent, ec) || ec) {
      break;
    }
    if (!std::filesystem::remove(parent, ec) || ec) {
      return std::unexpected(BuildError{"can't remove empty directory '" +
                                        parent.string() + "': " +
                                        ec.message()});
    }
    parent = parent.parent_path();
  }
  return {};
}

} // namespace

std::expected<std::string, BuildError>
normalizeManifestPath(std::string_view path) {
  return validatedRelativePath(path);
}

std::expected<Manifest, BuildError>
readManifest(const std::filesystem::path &outputDirectory) {
  const std::filesystem::path path = manifestPath(outputDirectory);
  std::error_code ec;
  const bool exists = std::filesystem::exists(path, ec);
  if (ec) {
    return std::unexpected(BuildError{"can't access previous manifest '" +
                                      path.string() + "': " + ec.message()});
  }
  if (!exists) {
    return Manifest{};
  }

  glz::generic node;
  std::string buffer;
  const glz::error_ctx error = glz::read_file_json(node, path.string(), buffer);
  if (error) {
    return std::unexpected(BuildError{"malformed manifest '" + path.string() +
                                      "': " +
                                      glz::format_error(error, buffer)});
  }
  if (!node.is_object()) {
    return std::unexpected(BuildError{"malformed manifest '" + path.string() +
                                      "': expected a JSON object"});
  }
  const glz::generic::object_t &object = node.get<glz::generic::object_t>();
  if (object.size() != 3 || !object.contains("version") ||
      !object.contains("generator") || !object.contains("outputs")) {
    return std::unexpected(BuildError{"malformed manifest '" + path.string() +
                                      "': expected version, generator and "
                                      "outputs"});
  }

  const glz::generic &version = object.at("version");
  if (!version.is_number() || version.get<double>() != 1.0) {
    return std::unexpected(BuildError{"malformed manifest '" + path.string() +
                                      "': unsupported version"});
  }
  const glz::generic &generator = object.at("generator");
  if (!generator.is_string() || generator.get<std::string>() != "s3g") {
    return std::unexpected(BuildError{"malformed manifest '" + path.string() +
                                      "': generator must be 's3g'"});
  }

  std::vector<std::string> paths;
  if (!readStringArray(object, "outputs", paths)) {
    return std::unexpected(BuildError{"malformed manifest '" + path.string() +
                                      "': outputs must be a list of strings"});
  }

  Manifest manifest;
  for (const std::string &raw : paths) {
    const std::expected<std::string, BuildError> safe =
        validatedRelativePath(raw);
    if (!safe) {
      return std::unexpected(BuildError{"malformed manifest '" + path.string() +
                                        "': " + safe.error().formatted()});
    }
    if (*safe != raw) {
      return std::unexpected(BuildError{"malformed manifest '" + path.string() +
                                        "': output path '" + raw +
                                        "' is not normalized"});
    }
    manifest.outputs.insert(*safe);
  }
  return manifest;
}

std::expected<void, BuildError>
writeManifest(const std::filesystem::path &outputDirectory,
              const Manifest &manifest) {
  Manifest normalized;
  normalized.version = manifest.version;
  for (const std::string &output : manifest.outputs) {
    const std::expected<std::string, BuildError> safe =
        validatedRelativePath(output);
    if (!safe) {
      return std::unexpected(safe.error());
    }
    normalized.outputs.insert(*safe);
  }
  return writeFileAtomic(manifestPath(outputDirectory),
                         serializeManifest(normalized));
}

std::expected<void, BuildError>
removeStaleOutputs(const std::filesystem::path &outputDirectory,
                   const Manifest &previous, const Manifest &current) {
  std::error_code ec;
  if (!std::filesystem::is_directory(outputDirectory, ec)) {
    if (ec) {
      return std::unexpected(BuildError{"can't access output directory '" +
                                        outputDirectory.string() + "': " +
                                        ec.message()});
    }
    return {};
  }

  std::vector<std::string> stale;
  for (const std::string &path : previous.outputs) {
    if (!current.outputs.contains(path)) {
      stale.push_back(path);
    }
  }
  std::ranges::sort(stale);
  for (const std::string &relative : stale) {
    const std::expected<std::string, BuildError> safe =
        validatedRelativePath(relative);
    if (!safe) {
      return std::unexpected(safe.error());
    }
    const std::expected<void, BuildError> removed =
        removeOneStale(outputDirectory, *safe);
    if (!removed) {
      return removed;
    }
    const std::expected<void, BuildError> pruned =
        pruneEmptyParents(outputDirectory, *safe);
    if (!pruned) {
      return pruned;
    }
  }
  return {};
}

} // namespace s3g
