// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "render/template.hpp"
#include <algorithm>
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

std::string_view trim(std::string_view text) {
  const size_t first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) {
    return {};
  }
  const size_t last = text.find_last_not_of(" \t\r\n");
  return text.substr(first, last - first + 1);
}

struct BlockTag {
  std::string_view name;
  Node::Kind kind;
  std::string_view missingKeyError;
};

constexpr BlockTag kBlockTags[]{
    {"when", Node::Kind::When, "{{#when}} requires a key"},
    {"each", Node::Kind::Each, "{{#each}} requires a key"},
};

const BlockTag *findBlockTag(std::string_view name) {
  const auto found = std::ranges::find(kBlockTags, name, &BlockTag::name);
  return found == std::ranges::end(kBlockTags) ? nullptr : &*found;
}

// Stops at expectedEnd, or at end of text when expectedEnd is empty. Position
// advances past parsed input. elseSeen and elseOut are null outside a block.
std::expected<void, BuildError> parseNodes(std::string_view text,
                                           size_t &position,
                                           std::string_view expectedEnd,
                                           std::vector<Node> &out,
                                           bool *elseSeen = nullptr,
                                           std::vector<Node> *elseOut = nullptr) {
  std::vector<Node> *target = &out;
  while (position < text.size()) {
    const size_t open = text.find("{{", position);

    if (open == std::string_view::npos) {
      if (position < text.size()) {
        Node node;
        node.kind = Node::Kind::Text;
        node.text = std::string{text.substr(position)};
        target->push_back(std::move(node));
      }
      position = text.size();
      break;
    }

    if (open > position) {
      Node node;
      node.kind = Node::Kind::Text;
      node.text = std::string{text.substr(position, open - position)};
      target->push_back(std::move(node));
    }

    const size_t close = text.find("}}", open + 2);
    if (close == std::string_view::npos) {
      Node node;
      node.kind = Node::Kind::Text;
      node.text = std::string{text.substr(open)};
      target->push_back(std::move(node));
      position = text.size();
      break;
    }

    const std::string_view token =
        trim(text.substr(open + 2, close - open - 2));
    position = close + 2;

    if (token == "else") {
      if (elseSeen == nullptr || elseOut == nullptr) {
        return std::unexpected(
            at("{{else}} is only valid inside a when or each block", open));
      }
      if (*elseSeen) {
        return std::unexpected(
            at("a block may contain at most one {{else}}", open));
      }
      *elseSeen = true;
      target = elseOut;
      continue;
    }

    if (token.starts_with("else ")) {
      return std::unexpected(at(
          "{{else if}} is not supported; nest a {{#when}} inside the else "
          "branch",
          open));
    }

    if (token.starts_with('#')) {
      const std::string_view rest = token.substr(1);
      const std::string_view name = rest.substr(0, rest.find(' '));
      const BlockTag *tag = findBlockTag(name);
      if (tag == nullptr) {
        return std::unexpected(
            at("unknown block tag '{{" + std::string{token} + "}}'", open));
      }

      const std::string_view key = trim(rest.substr(name.size()));
      if (key.empty()) {
        return std::unexpected(at(std::string{tag->missingKeyError}, open));
      }

      Node node;
      node.kind = tag->kind;
      node.name = std::string{key};
      node.byteOffset = open;

      bool childElseSeen = false;
      const std::expected<void, BuildError> childResult =
          parseNodes(text, position, tag->name, node.children, &childElseSeen,
                     &node.elseChildren);
      if (!childResult) {
        return childResult;
      }

      target->push_back(std::move(node));
      continue;
    }

    if (token.starts_with('/')) {
      const std::string_view name = token.substr(1);
      if (findBlockTag(name) == nullptr) {
        return std::unexpected(
            at("unknown closing tag '{{" + std::string{token} + "}}'", open));
      }
      if (name == expectedEnd) {
        return {};
      }
      return std::unexpected(
          at("mismatched closing tag '{{" + std::string{token} + "}}'", open));
    }

    if (token == "slot") {
      return std::unexpected(at("{{slot}} requires a name", open));
    }

    if (token.starts_with("slot ")) {
      const std::string_view name = trim(token.substr(5));

      if (name.empty()) {
        return std::unexpected(at("{{slot}} requires a name", open));
      }

      Node node;
      node.kind = Node::Kind::Slot;
      node.name = std::string{name};
      node.byteOffset = open;
      target->push_back(std::move(node));
      continue;
    }

    Node node;
    node.kind = Node::Kind::Value;
    node.name = std::string{token};
    node.byteOffset = open;
    target->push_back(std::move(node));
  }

  if (!expectedEnd.empty()) {
    return std::unexpected(at(
        "unclosed block '{{#" + std::string{expectedEnd} + "}}'", text.size()));
  }

  return {};
}

std::expected<const std::vector<Node> *, BuildError>
frameNodes(const Frame &frame,
           const std::map<std::string, std::vector<Node>> &snippets) {
  const auto found = snippets.find(frame.snippet);
  if (found == snippets.end()) {
    return std::unexpected(
        BuildError{"unknown snippet '" + frame.snippet + "'"});
  }
  return &found->second;
}

// Scope stack is innermost frame first. Events are attributed to snippet.
// events, when set, records every tag lookup.
std::expected<void, BuildError>
renderNodes(const std::vector<Node> &nodes, const Scope &scope,
            const std::map<std::string, std::vector<Node>> &snippets,
            std::string_view snippet, std::vector<ResolutionEvent> *events,
            std::string &out) {
  for (const Node &node : nodes) {

    switch (node.kind) {

    case Node::Kind::Text:
      out += node.text;
      break;

    case Node::Kind::Value: {
      const std::string *value = scope.lookupValue(node.name);
      if (events != nullptr) {
        events->emplace_back(Node::Kind::Value, std::string{snippet},
                             node.byteOffset, node.name, value != nullptr);
      }
      if (value != nullptr) {
        out += *value;
      }
      break;
    }

    case Node::Kind::Slot: {
      const Frame &current = *scope.stack.back();
      const auto found = current.slots.find(node.name);
      if (events != nullptr) {
        events->emplace_back(Node::Kind::Slot, std::string{snippet},
                             node.byteOffset, node.name,
                             found != current.slots.end());
      }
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
        const std::expected<void, BuildError> result = renderNodes(
            childTree, childScope, snippets, child.snippet, events, out);
        if (!result) {
          return result;
        }
      }
      break;
    }

    case Node::Kind::When: {
      const std::string *value = scope.lookupValue(node.name);
      const std::vector<Frame> *list = nullptr;
      bool show = value != nullptr && isTruthy(*value);
      if (!show) {
        list = scope.lookupList(node.name);
        show = list != nullptr && !list->empty();
      }
      if (events != nullptr) {
        events->emplace_back(Node::Kind::When, std::string{snippet},
                             node.byteOffset, node.name,
                             value != nullptr || list != nullptr);
      }
      const std::vector<Node> &selected =
          show ? node.children : node.elseChildren;
      const std::expected<void, BuildError> result =
          renderNodes(selected, scope, snippets, snippet, events, out);
      if (!result) {
        return result;
      }
      // The soundness pass must see the unselected branch too. Render it into
      // a discarded buffer to record its lookups without leaking output.
      if (!node.elseChildren.empty()) {
        const std::vector<Node> &unselected =
            show ? node.elseChildren : node.children;
        std::string discarded;
        const std::expected<void, BuildError> unselectedResult = renderNodes(
            unselected, scope, snippets, snippet, events, discarded);
        if (!unselectedResult) {
          return unselectedResult;
        }
      }
      break;
    }

    case Node::Kind::Each: {
      const std::vector<Frame> *list = scope.lookupList(node.name);
      if (events != nullptr) {
        events->emplace_back(Node::Kind::Each, std::string{snippet},
                             node.byteOffset, node.name, list != nullptr);
      }
      if (list == nullptr || list->empty()) {
        if (!node.elseChildren.empty()) {
          const std::expected<void, BuildError> result = renderNodes(
              node.elseChildren, scope, snippets, snippet, events, out);
          if (!result) {
            return result;
          }
          // The loop body is unselected. Soundness needs to see the names
          // it references.
          std::string discarded;
          const std::expected<void, BuildError> unselectedResult = renderNodes(
              node.children, scope, snippets, snippet, events, discarded);
          if (!unselectedResult) {
            return unselectedResult;
          }
        }
        break;
      }
      for (const Frame &item : *list) {
        Scope itemScope = scope;
        itemScope.stack.push_back(&item);
        const std::expected<void, BuildError> result = renderNodes(
            node.children, itemScope, snippets, snippet, events, out);
        if (!result) {
          return result;
        }
      }
      // Keep else-only references visible to soundness even when the list has
      // items. The branch is rendered to a discarded buffer.
      if (!node.elseChildren.empty()) {
        std::string discarded;
        const std::expected<void, BuildError> result = renderNodes(
            node.elseChildren, scope, snippets, snippet, events, discarded);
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

const std::string *Scope::lookupValue(std::string_view name) const {
  for (const Frame *frame : std::ranges::reverse_view(stack)) {
    const auto found = frame->values.find(name);
    if (found != frame->values.end()) {
      return &found->second;
    }
  }
  return nullptr;
}

const std::vector<Frame> *Scope::lookupList(std::string_view name) const {
  for (const Frame *frame : std::ranges::reverse_view(stack)) {
    const auto found = frame->lists.find(name);
    if (found != frame->lists.end()) {
      return &found->second;
    }
  }
  return nullptr;
}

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
               std::string &out, std::vector<ResolutionEvent> *events) {
  Scope scope;
  scope.stack.push_back(&frame);

  return renderNodes(nodes, scope, snippets, frame.snippet, events, out);
}

} // namespace tpl
} // namespace s3g
