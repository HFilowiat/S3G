// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "template.hpp"
#include <cstddef>
#include <expected>
#include <map>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace s3g {
namespace tpl {
namespace {

/// @brief Trims leading and trailing whitespace.
/// @param text Text to trim.
/// @return The trimmed view.
std::string_view trim(std::string_view text) {
  const size_t first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) {
    return {};
  }
  const size_t last = text.find_last_not_of(" \t\r\n");
  return text.substr(first, last - first + 1);
}

/// @brief Builds a BuildError for a template source position.
/// @param message Failure reason.
/// @param offset Byte offset of the offending "{{" tag.
/// @return The error with its offset set and no position yet.
BuildError tplError(std::string message, size_t offset) {
  return {std::move(message), {}, offset, 0, 0};
}

/// @brief Block opening tags: token prefix, resulting node kind, error text
/// when the key is missing.
constexpr struct BlockTag {
  std::string_view prefix;
  Node::Kind kind;
  std::string_view missingKeyError;
} kBlockTags[]{
    {"#when ", Node::Kind::When, "{{#when}} requires a key"},
    {"#each ", Node::Kind::Each, "{{#each}} requires a key"},
};

/// @brief Parses nodes until the matching closing tag or end of text.
/// @param text Template contents.
/// @param position Current scan position, advanced past parsed input.
/// @param expectedEnd Closing tag to stop at ("when"/"each"), empty at top.
/// @param out Nodes appended here.
/// @return void on success, or a BuildError with byte offset.
std::expected<void, BuildError> parseNodes(std::string_view text,
                                           size_t &position,
                                           std::string_view expectedEnd,
                                           std::vector<Node> &out) {
  while (position < text.size()) {
    const size_t open = text.find("{{", position);

    if (open == std::string_view::npos) {
      if (position < text.size()) {
        Node node;
        node.kind = Node::Kind::Text;
        node.text = std::string{text.substr(position)};
        out.push_back(std::move(node));
      }
      position = text.size();
      break;
    }

    if (open > position) {
      Node node;
      node.kind = Node::Kind::Text;
      node.text = std::string{text.substr(position, open - position)};
      out.push_back(std::move(node));
    }

    const size_t close = text.find("}}", open + 2);
    if (close == std::string_view::npos) {
      Node node;
      node.kind = Node::Kind::Text;
      node.text = std::string{text.substr(open)};
      out.push_back(std::move(node));
      position = text.size();
      break;
    }

    const std::string_view token =
        trim(text.substr(open + 2, close - open - 2));
    position = close + 2;

    if (token == "#when" || token == "#each") {
      return std::unexpected(
          tplError("{{" + std::string{token} + "}} requires a key", open));
    }

    bool matchedBlock = false;
    for (const BlockTag &tag : kBlockTags) {
      if (!token.starts_with(tag.prefix)) {
        continue;
      }

      const std::string_view name = trim(token.substr(tag.prefix.size()));
      if (name.empty()) {
        return std::unexpected(
            tplError(std::string{tag.missingKeyError}, open));
      }

      Node node;
      node.kind = tag.kind;
      node.name = std::string{name};
      node.byteOffset = open;

      std::expected<void, BuildError> childResult =
          parseNodes(text, position, trim(tag.prefix.substr(1)), node.children);
      if (!childResult) {
        return childResult;
      }

      out.push_back(std::move(node));
      matchedBlock = true;
      break;
    }
    if (matchedBlock) {
      continue;
    }

    // TODO: Clean this up, should probably be a switch
    if (token == "/when" || token == "/each") {
      const std::string_view closing = token.substr(1);

      if (closing == expectedEnd) {
        return {};
      }

      return std::unexpected(tplError(
          "mismatched closing tag '{{" + std::string{token} + "}}'", open));
    }

    if (token.starts_with("/")) {
      return std::unexpected(tplError(
          "unknown closing tag '{{" + std::string{token} + "}}'", open));
    }

    if (token.starts_with("#")) {
      return std::unexpected(
          tplError("unknown block tag '{{" + std::string{token} + "}}'", open));
    }

    if (token == "slot") {
      return std::unexpected(tplError("{{slot}} requires a name", open));
    }

    if (token.starts_with("slot ")) {
      const std::string_view name = trim(token.substr(5));

      if (name.empty()) {
        return std::unexpected(tplError("{{slot}} requires a name", open));
      }

      Node node;
      node.kind = Node::Kind::Slot;
      node.name = std::string{name};
      node.byteOffset = open;
      out.push_back(std::move(node));
      continue;
    }

    Node node;
    node.kind = Node::Kind::Value;
    node.name = std::string{token};
    node.byteOffset = open;
    out.push_back(std::move(node));
  }

  if (!expectedEnd.empty()) {
    return std::unexpected(tplError(
        "unclosed block '{{#" + std::string{expectedEnd} + "}}'", text.size()));
  }

  return {};
}

/// @brief Scope chain for value and list lookup.
struct Scope {
  std::vector<const Frame *> stack;

  /// @brief Walks the scope from innermost out to find a value.
  /// @param name Value key to find.
  /// @return The value, or nullptr if not found.
  const std::string *lookupValue(std::string_view name) const {
    for (const Frame *frame : std::ranges::reverse_view(stack)) {
      const auto found = frame->values.find(std::string{name});
      if (found != frame->values.end()) {
        return &found->second;
      }
    }
    return nullptr;
  }

  /// @brief Walks the scope from innermost out to find a list.
  /// @param name List key to look up.
  /// @return The list, or nullptr if not found.
  const std::vector<Frame> *lookupList(std::string_view name) const {
    for (const Frame *frame : std::ranges::reverse_view(stack)) {
      const auto found = frame->lists.find(std::string{name});
      if (found != frame->lists.end()) {
        return &found->second;
      }
    }
    return nullptr;
  }
};

/// @brief Locates the compiled nodes for a frame's snippet.
/// @param frame Frame whose snippet is looked up.
/// @param snippets Compiled snippets keyed by name.
/// @return The compiled nodes, or the reason the snippet is unknown.
std::expected<const std::vector<Node> *, BuildError>
frameNodes(const Frame &frame,
           const std::map<std::string, std::vector<Node>> &snippets) {
  const auto found = snippets.find(frame.snippet);
  if (found == snippets.end()) {
    return std::unexpected(
        BuildError{"unknown snippet '" + frame.snippet + "'", {}, 0, 0, 0});
  }
  return &found->second;
}

/// @brief Renders a list of nodes within a scope.
/// @param nodes Nodes to render.
/// @param scope Current scope chain (innermost frame on top).
/// @param snippets Compiled snippets keyed by name.
/// @param out Rendered output appended here.
/// @return void on success, or a failure reason.
std::expected<void, BuildError>
renderNodes(const std::vector<Node> &nodes, const Scope &scope,
            const std::map<std::string, std::vector<Node>> &snippets,
            std::string &out) {
  for (const Node &node : nodes) {

    switch (node.kind) {

    case Node::Kind::Text:
      out += node.text;
      break;

    case Node::Kind::Value: {
      const std::string *value = scope.lookupValue(node.name);
      if (value != nullptr) {
        out += *value;
      }
      break;
    }

    case Node::Kind::Slot: {
      const Frame &current = *scope.stack.back();
      const auto found = current.slots.find(node.name);
      if (found == current.slots.end()) {
        break;
      }
      for (const Frame &child : found->second) {
        const std::expected<const std::vector<Node> *, BuildError> childNodes =
            frameNodes(child, snippets);
        if (!childNodes) {
          return std::unexpected(childNodes.error());
        }
        const std::vector<Node> &childTree = *childNodes.value();
        Scope childScope = scope;
        childScope.stack.push_back(&child);
        const std::expected<void, BuildError> result =
            renderNodes(childTree, childScope, snippets, out);
        if (!result) {
          return result;
        }
      }
      break;
    }

    case Node::Kind::When: {
      const std::string *value = scope.lookupValue(node.name);
      bool show = value != nullptr && isTruthy(*value);
      if (!show) {
        const std::vector<Frame> *list = scope.lookupList(node.name);
        show = list != nullptr && !list->empty();
      }
      if (show) {
        const std::expected<void, BuildError> result =
            renderNodes(node.children, scope, snippets, out);
        if (!result) {
          return result;
        }
      }
      break;
    }

    case Node::Kind::Each: {
      const std::vector<Frame> *list = scope.lookupList(node.name);
      if (list == nullptr) {
        break;
      }
      for (const Frame &item : *list) {
        Scope itemScope = scope;
        itemScope.stack.push_back(&item);
        const std::expected<void, BuildError> result =
            renderNodes(node.children, itemScope, snippets, out);
        if (!result) {
          return result;
        }
      }
      break;
    }
    }
  }
  return {};
}

} // namespace

std::pair<size_t, size_t> offsetToLineCol(std::string_view text,
                                          size_t offset) {
  size_t line = 1;
  size_t col = 1;

  for (size_t i = 0; i < offset && i < text.size(); ++i) {
    if (text[i] == '\n') {
      ++line;
      col = 1;
    } else {
      ++col;
    }
  }
  return {line, col};
}

bool isTruthy(std::string_view value) {
  return !(value.empty() || value == "false" || value == "0");
}

std::expected<std::vector<Node>, BuildError>
parseTemplate(std::string_view text) {
  std::vector<Node> nodes;

  size_t position = 0;

  std::expected<void, BuildError> result =
      parseNodes(text, position, std::string_view{}, nodes);
  if (!result) {
    return std::unexpected(result.error());
  }

  return nodes;
}

std::expected<void, BuildError>
renderTemplate(const std::vector<Node> &nodes, const Frame &frame,
               const std::map<std::string, std::vector<Node>> &snippets,
               std::string &out) {
  Scope scope;
  scope.stack.push_back(&frame);

  return renderNodes(nodes, scope, snippets, out);
}

} // namespace tpl
} // namespace s3g
