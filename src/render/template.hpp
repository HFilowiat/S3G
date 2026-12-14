// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "core/build_error.hpp"
#include <cstddef>
#include <expected>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace s3g {
namespace tpl {

/// @brief Frame value map with transparent key lookup.
using ValueMap = std::map<std::string, std::string, std::less<>>;

struct Frame {
  std::string snippet;
  ValueMap values;
  std::map<std::string, std::vector<Frame>, std::less<>> lists;
  std::map<std::string, std::vector<Frame>, std::less<>> slots;
};

/// @brief A list of child frames.
using FrameList = std::vector<Frame>;

/// @brief Named lists or slots of child frames.
using FrameMap = std::map<std::string, FrameList, std::less<>>;

/// @brief Scope chain for value and list lookup, internal to the renderer.
struct Scope {
  std::vector<const Frame *> stack;

  /// @brief Walks the scope from innermost out to find a value.
  /// @param name Value key to find.
  /// @return The value, or nullptr if not found.
  const std::string *lookupValue(std::string_view name) const;

  /// @brief Walks the scope from innermost out to find a list.
  /// @param name List key to look up.
  /// @return The list, or nullptr if not found.
  const std::vector<Frame> *lookupList(std::string_view name) const;
};

struct Node {
  enum class Kind { Text, Value, Slot, When, Each };
  Kind kind = Kind::Text;
  std::string text;
  std::string name;
  std::vector<Node> children;
  std::vector<Node> elseChildren; ///< Populated by {{else}} in when/each.
  size_t byteOffset = 0;          // Byte offset of "{{" for tag nodes
};

/// @brief One tag lookup performed by the renderer while rendering. The
/// soundness pass consumes these events instead of walking templates again.
struct ResolutionEvent {
  Node::Kind kind;     ///< Tag kind that performed the lookup.
  std::string snippet; ///< Snippet stem owning the tag.
  size_t byteOffset{}; ///< Byte offset of "{{" in that snippet.
  std::string name;    ///< Value/list/slot name looked up.
  bool resolved{};     ///< Whether the lookup produced a usable value.
};

/// @brief Converts a byte offset to line and column
/// @param text Source text
/// @param offset Byte offset into text
/// @return {line, column}
std::pair<size_t, size_t> offsetToLineCol(std::string_view text, size_t offset);

/// @brief Decides whether a value satisfies {{#when}}. Rendering only;
/// the soundness pass consumes ResolutionEvents instead if no value is
/// involved.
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
/// @param events When not null, every tag lookup is recorded here in render
/// order.
/// @return void on success, or a structured BuildError.
std::expected<void, BuildError>
renderTemplate(const std::vector<Node> &nodes, const Frame &frame,
               const std::map<std::string, std::vector<Node>> &snippets,
               std::string &out,
               std::vector<ResolutionEvent> *events = nullptr);

} // namespace tpl
} // namespace s3g
