// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#pragma once

#include "build_error.hpp"
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace s3g {
namespace prose {
enum class NodeKind {
  // Block nodes
  Document,
  Heading, // data = level ("1" - "6")
  Paragraph,
  List, // data = "ol" || "ul"
  ListItem,
  CodeBlock, // data = lang, text = code
  Blockquote,
  ThematicBreak,
  Table,
  TableHead,
  TableBody,
  TableRow,
  TableHeader,
  TableCell,

  // inline nodes
  Text,
  Bold,
  Italic,
  Strikethrough,
  InlineCode,
  Link,  // data = url, text = link text
  Image, // data = url, text = alt text
  LineBreak,
};

struct Node {
  NodeKind kind;
  std::string text;
  std::string data;
  std::vector<Node> children;
};

enum class Format {
  Markdown,
  PlainText,
  Unknown,
};

/// @brief Parse a markdown string into prose AST (via md4c)
std::expected<Node, BuildError> parseMarkdown(std::string_view text);

/// @brief Parse plain text into prose AST (hand rolled)
std::expected<Node, BuildError> parsePlainText(std::string_view text);

/// @brief Auto detect format from extension, read file, parse
std::expected<Node, BuildError> parseFile(const std::filesystem::path &path);

/// @brief Render prose AST into HTML
std::string renderHtml(const Node &root);

/// @brief Detect format from file extension
Format detectFormat(const std::filesystem::path &path);

/// @brief Visits every node of a kind in document order.
/// @param root Subtree to walk.
/// @param kind Node kind to match.
/// @param fn Called with each matching node.
template <typename Fn>
void visitNodes(const Node &root, NodeKind kind, Fn &&fn) {
  if (root.kind == kind) {
    fn(root);
    return;
  }
  for (const Node &child : root.children) {
    visitNodes(child, kind, fn);
  }
}

} // namespace prose
} // namespace s3g
