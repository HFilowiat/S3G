// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "prose.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace s3g {
namespace prose {
namespace {

/// @brief Splits text into lines.
/// @param text Text to split
/// @return a vector containing lines
std::vector<std::string> splitLines(std::string_view text) {
  std::vector<std::string> lines;

  size_t start = 0;

  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) {
      lines.emplace_back(text.substr(start));
      break;
    }
    lines.emplace_back(text.substr(start, end - start));
    start = end + 1;
  }
  return lines;
}

/// @brief Checks if a line is blank (empty or whitespace)
bool isBlankLine(const std::string &line) {
  return std::all_of(line.begin(), line.end(),
                     [](unsigned char c) { return std::isspace(c); });
}

void inlineFromLine(const std::string &line, Node &parent) {
  constexpr std::string_view twoSpaces = "  ";
  size_t position = 0;
  while (position < line.size()) {
    size_t brk = line.find(twoSpaces, position);

    if (brk == std::string::npos) {
      Node text;
      text.kind = NodeKind::Text;
      text.text = line.substr(position);
      parent.children.push_back(std::move(text));
      break;
    }

    if (brk > position) {
      Node text;
      text.kind = NodeKind::Text;
      text.text = line.substr(position, brk - position);
      parent.children.push_back(std::move(text));
    }

    Node br;
    br.kind = NodeKind::LineBreak;
    parent.children.push_back(std::move(br));
    position = brk + 2;
  }
}

} // namespace

std::expected<Node, BuildError> parsePlainText(std::string_view text) {
  std::vector<std::string> lines = splitLines(text);
  Node root;
  root.kind = NodeKind::Document;

  Node currentParagraph;
  currentParagraph.kind = NodeKind::Paragraph;
  bool inParagraph = false;

  for (const std::string &line : lines) {
    if (isBlankLine(line)) {
      if (inParagraph && !currentParagraph.children.empty()) {
        root.children.push_back(std::move(currentParagraph));
        currentParagraph = Node{};
        currentParagraph.kind = NodeKind::Paragraph;
        inParagraph = false;
      }
      continue;
    }

    if (inParagraph) {
      Node br;
      br.kind = NodeKind::LineBreak;
      currentParagraph.children.push_back(std::move(br));
    }
    inlineFromLine(line, currentParagraph);
    inParagraph = true;
  }

  if (inParagraph && !currentParagraph.children.empty()) {
    root.children.push_back(std::move(currentParagraph));
  }
  return root;
}

} // namespace prose
} // namespace s3g
