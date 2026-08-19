// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "template.hpp"
#include <cstddef>
#include <expected>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

/// @brief Parses nodes until the matching closing tag or end of text.
/// @param text Template contents.
/// @param position Current scan position, advanced past parsed input.
/// @param expectedEnd Closing tag to stop at ("when"/"each"), empty at top.
/// @param out Nodes appended here.
/// @return void on success, or a parse error with byte offset.
std::expected<void, tpl::ParseError> parseNodes(std::string_view text,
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

    if (token == "items") {
      Node node;
      node.kind = Node::Kind::ItemsSlot;
      out.push_back(std::move(node));
      continue;
    }

    if (token == "navbar") {
      Node node;
      node.kind = Node::Kind::NavbarSlot;
      out.push_back(std::move(node));
      continue;
    }

    if (token == "#when") {
      return std::unexpected(ParseError{"{{#when}} requires a key", open});
    }

    if (token.starts_with("#when ")) {
      const std::string_view name = trim(token.substr(6));

      if (name.empty()) {
        return std::unexpected(ParseError{"{{#when}} requires a key", open});
      }

      Node node;
      node.kind = Node::Kind::When;
      node.name = std::string{name};

      std::expected<void, ParseError> childResult =
          parseNodes(text, position, "when", node.children);
      if (!childResult) {
        return childResult;
      }

      out.push_back(std::move(node));
      continue;
    }

    if (token == "#each") {
      return std::unexpected(ParseError{"{{#each}} requires a key", open});
    }

    if (token.starts_with("#each ")) {
      const std::string_view name = trim(token.substr(6));

      if (name.empty()) {
        return std::unexpected(ParseError{"{{#each}} requires a key", open});
      }

      Node node;
      node.kind = Node::Kind::Each;
      node.name = std::string{name};

      std::expected<void, ParseError> childResult =
          parseNodes(text, position, "each", node.children);
      if (!childResult) {
        return childResult;
      }

      out.push_back(std::move(node));
      continue;
    }

    if (token == "/when" || token == "/each") {
      const std::string_view closing = token.substr(1);

      if (closing == expectedEnd) {
        return {};
      }

      return std::unexpected(ParseError{
          "mismatched closing tag '{{" + std::string{token} + "}}'", open});
    }

    if (token.starts_with("/")) {
      return std::unexpected(ParseError{
          "unknown closing tag '{{" + std::string{token} + "}}'", open});
    }

    if (token.starts_with("#")) {
      return std::unexpected(ParseError{
          "unknown block tag '{{" + std::string{token} + "}}'", open});
    }

    Node node;
    node.kind = Node::Kind::Value;
    node.name = std::string{token};
    out.push_back(std::move(node));
  }

  if (!expectedEnd.empty()) {
    return std::unexpected(ParseError{
        "unclosed block '{{#" + std::string{expectedEnd} + "}}'", text.size()});
  }

  return {};
}

/// @brief Scope chain for value and list lookup.
struct Scope {
  std::vector<const Frame *> stack;
  const Frame *navbar = nullptr;

  /// @brief Walks the scope from innermost out to find a value.
  /// @param name Value key to find.
  /// @return The value, or nullptr if not found.
  const std::string *lookupValue(std::string_view name) const {
    for (std::vector<const Frame *>::const_reverse_iterator iter =
             stack.rbegin();
         iter != stack.rend(); ++iter) {
      const std::map<std::string, std::string> &values = (*iter)->values;
      const std::map<std::string, std::string>::const_iterator found =
          values.find(std::string{name});
      if (found != values.end()) {
        return &found->second;
      }
    }
    return nullptr;
  }

  /// @brief Walks the scope from innermost out to find a list.
  /// @param name List key to look up.
  /// @return The list, or nullptr if not found.
  const std::vector<Frame> *lookupList(std::string_view name) const {

    for (std::vector<const Frame *>::const_reverse_iterator iter =
             stack.rbegin();
         iter != stack.rend(); ++iter) {

      const std::map<std::string, std::vector<Frame>> &lists = (*iter)->lists;
      const std::map<std::string, std::vector<Frame>>::const_iterator found =
          lists.find(std::string{name});

      if (found != lists.end()) {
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
std::expected<const std::vector<Node> *, std::string>
frameNodes(const Frame &frame,
           const std::map<std::string, std::vector<Node>> &snippets) {

  const std::map<std::string, std::vector<Node>>::const_iterator found =
      snippets.find(frame.snippet);

  if (found == snippets.end()) {
    return std::unexpected("unknown snippet '" + frame.snippet + "'");
  }

  return &found->second;
}

/// @brief Renders a list of nodes within a scope.
/// @param nodes Nodes to render.
/// @param scope Current scope chain (innermost frame on top).
/// @param snippets Compiled snippets keyed by name.
/// @param out Rendered output appended here.
/// @return void on success, or a failure reason.
std::expected<void, std::string>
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

    case Node::Kind::ItemsSlot: {
      const Frame &current = *scope.stack.back();
      for (const Frame &child : current.children) {
        const std::expected<const std::vector<Node> *, std::string> childNodes =
            frameNodes(child, snippets);
        if (!childNodes) {
          return std::unexpected(childNodes.error());
        }
        const std::vector<Node> &childTree = *childNodes.value();
        Scope childScope = scope;
        childScope.stack.push_back(&child);
        const std::expected<void, std::string> result =
            renderNodes(childTree, childScope, snippets, out);
        if (!result) {
          return result;
        }
      }
      break;
    }

    case Node::Kind::NavbarSlot: {
      if (scope.navbar == nullptr) {
        break;
      }
      const std::expected<const std::vector<Node> *, std::string> navbarNodes =
          frameNodes(*scope.navbar, snippets);
      if (!navbarNodes) {
        return std::unexpected(navbarNodes.error());
      }
      const std::vector<Node> &navbarTree = *navbarNodes.value();
      Scope navbarScope = scope;
      navbarScope.stack.push_back(scope.navbar);
      const std::expected<void, std::string> result =
          renderNodes(navbarTree, navbarScope, snippets, out);
      if (!result) {
        return result;
      }
      break;
    }

    case Node::Kind::When: {
      const std::string *value = scope.lookupValue(node.name);
      if (value != nullptr && !value->empty()) {
        const std::expected<void, std::string> result =
            renderNodes(node.children, scope, snippets, out);
        if (!result) {
          return result;
        }
      } else {
        const std::vector<Frame> *list = scope.lookupList(node.name);
        if (list != nullptr && !list->empty()) {
          const std::expected<void, std::string> result =
              renderNodes(node.children, scope, snippets, out);
          if (!result) {
            return result;
          }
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
        const std::expected<void, std::string> result =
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

std::expected<std::vector<Node>, tpl::ParseError>
parseTemplate(std::string_view text) {
  std::vector<Node> nodes;

  size_t position = 0;

  std::expected<void, ParseError> result =
      parseNodes(text, position, std::string_view{}, nodes);
  if (!result) {
    return std::unexpected(result.error());
  }

  return nodes;
}

std::expected<void, std::string>
renderTemplate(const std::vector<Node> &nodes, const Frame &frame,
               const std::map<std::string, std::vector<Node>> &snippets,
               const Frame *navbar, std::string &out) {
  Scope scope;
  scope.navbar = navbar;
  scope.stack.push_back(&frame);

  return renderNodes(nodes, scope, snippets, out);
}

} // namespace tpl
