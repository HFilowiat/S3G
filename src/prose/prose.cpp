// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "prose.hpp"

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
  case Format::PlainText:
    return parsePlainText(contents);
  default:
    return std::unexpected(
        BuildError{std::string{"unknown format for "} + path.string()});
  }
}

} // namespace prose
} // namespace s3g
