// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "build_error.hpp"
#include <cstddef>
#include <expected>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace s3g {
namespace tpl {

struct Frame {
  std::string snippet;
  std::map<std::string, std::string> values;
  std::map<std::string, std::vector<Frame>> lists;
  std::map<std::string, std::vector<Frame>> slots;
};

struct Node {
  enum class Kind { Text, Value, Slot, When, Each };
  Kind kind = Kind::Text;
  std::string text;
  std::string name;
  std::vector<Node> children;
  size_t byteOffset = 0; // Byte offset of "{{" for tag nodes
};

/// @brief Converts a byte offset to line and column
/// @param text Source text
/// @param offset Byte offset into text
/// @return {line, column}
std::pair<size_t, size_t> offsetToLineCol(std::string_view text, size_t offset);

/// @brief Decides whether a value satisfies {{#when}}, to shared by the
/// renderer and template soundness
/// @param value Value to test.
/// @return false for "", "false" and "0", true otherwise.
bool isTruthy(std::string_view value);

/// @brief Compiles a template string into a node tree, validating block tags.
/// @param text Template contents.
/// @return The parsed nodes, or a structured BuildError with a byte offset.
std::expected<std::vector<Node>, BuildError>
parseTemplate(std::string_view text);

/// @brief Renders a node tree against a frame and its nested snippets.
/// @param nodes Parsed nodes to render.
/// @param frame Context frame (values, lists, slots).
/// @param snippets Compiled snippets keyed by name, for slotted frames.
/// @param out Rendered output appended here.
/// @return void on success, or a structured BuildError.
std::expected<void, BuildError>
renderTemplate(const std::vector<Node> &nodes, const Frame &frame,
               const std::map<std::string, std::vector<Node>> &snippets,
               std::string &out);

} // namespace tpl
} // namespace s3g
