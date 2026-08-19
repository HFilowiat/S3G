// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include <cstddef>
#include <deque>
#include <expected>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace tpl {

struct Frame {
  std::string snippet;
  std::map<std::string, std::string> values;
  std::map<std::string, std::vector<Frame>> lists;
  std::deque<Frame> children;
};

struct Node {
  enum class Kind { Text, Value, ItemsSlot, NavbarSlot, When, Each };
  Kind kind = Kind::Text;
  std::string text;
  std::string name;
  std::vector<Node> children;
};

struct ParseError {
  std::string message;
  size_t byteOffset = 0;
};

/// @brief Converts a byte offset to line and columnd
/// @param text Source text
/// @param offset Byte offset into text
/// @return {line, column}
std::pair<size_t, size_t> offsetToLineCol(std::string_view text, size_t offset);

/// @brief Compiles a template string into a node tree, validating block tags.
/// @param text Template contents.
/// @return The parsed nodes, or a description of the parse error.
std::expected<std::vector<Node>, tpl::ParseError>
parseTemplate(std::string_view text);

/// @brief Renders a node tree against a frame and its nested snippets.
/// @param nodes Parsed nodes to render.
/// @param frame Context frame (values, children, lists).
/// @param snippets Compiled snippets keyed by name, for child frames.
/// @param navbar Navbar frame rendered for {{navbar}}, or nullptr.
/// @param out Rendered output appended here.
/// @return void on success, or a failure reason.
std::expected<void, std::string>
renderTemplate(const std::vector<Node> &nodes, const Frame &frame,
               const std::map<std::string, std::vector<Node>> &snippets,
               const Frame *navbar, std::string &out);

} // namespace tpl
