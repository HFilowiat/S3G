// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "prose/prose.hpp"

#include <expected>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace s3g {
namespace prose {

std::expected<Node, BuildError> parseFile(const std::filesystem::path &path) {
  std::ifstream stream(path);
  if (!stream) {
    return std::unexpected(
        BuildError{std::string{"can't open "} + path.string()});
  }
  const std::string contents(std::istreambuf_iterator<char>(stream), {});

  const Format fmt = detectFormat(path);
  switch (fmt) {
  case Format::Markdown:
    return parseMarkdown(contents);
  default:
    return std::unexpected(
        BuildError{std::string{"unknown format for "} + path.string()});
  }
}

const std::expected<Node, BuildError> &
Cache::load(const std::filesystem::path &path) {
  const std::string key = path.lexically_normal().generic_string();
  const auto found = parses_.find(key);
  if (found != parses_.end()) {
    return found->second;
  }
  return parses_.emplace(key, parseFile(path)).first->second;
}

const std::expected<std::string, BuildError> &
Cache::render(const std::filesystem::path &path) {
  const std::string key = path.lexically_normal().generic_string();
  const auto found = renditions_.find(key);
  if (found != renditions_.end()) {
    return found->second;
  }
  const std::expected<Node, BuildError> &parsed = load(path);
  if (!parsed) {
    return renditions_.emplace(key, std::unexpected(parsed.error()))
        .first->second;
  }
  return renditions_.emplace(key, renderHtml(*parsed)).first->second;
}

} // namespace prose
} // namespace s3g
