// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "prose.hpp"

#include <cstddef>
#include <expected>
#include <md4c.h>
#include <string>
#include <string_view>
#include <vector>

namespace s3g {
namespace prose {
namespace {

/// @brief Accumulator state for building the AST from md4c callbacks.
/// Open nodes are owned by the stack and attached to their parent only when
/// closed, so no node address outlives a container. This keeps std::vector
/// children safe under reallocation.
struct ParseState {
  std::vector<Node> stack;

  ParseState() {
    Node doc;
    doc.kind = NodeKind::Document;
    stack.push_back(std::move(doc));
  }

  /// @brief Opens a new node that owns its subtree until closed.
  void push(Node node) { stack.push_back(std::move(node)); }

  /// @brief Closes the current node and attaches it to its parent.
  void pop() {
    Node finished = std::move(stack.back());
    stack.pop_back();
    stack.back().children.push_back(std::move(finished));
  }

  /// @brief Appends raw text to the current node as a Text child.
  void appendText(const char *text, MD_SIZE size) {
    Node textNode;
    textNode.kind = NodeKind::Text;
    textNode.text.assign(text, size);
    stack.back().children.push_back(std::move(textNode));
  }
};

/// @brief Pushes a new child node onto the currently open node.
void pushNode(ParseState &state, NodeKind kind, std::string data = {}) {
  Node node;
  node.kind = kind;
  node.data = std::move(data);
  state.push(std::move(node));
}

/// @brief md4c block types that carry no payload beyond their node kind.
constexpr std::pair<MD_BLOCKTYPE, NodeKind> kSimpleBlocks[] = {
    {MD_BLOCK_P, NodeKind::Paragraph},
    {MD_BLOCK_LI, NodeKind::ListItem},
    {MD_BLOCK_QUOTE, NodeKind::Blockquote},
    {MD_BLOCK_HR, NodeKind::ThematicBreak},
    {MD_BLOCK_TABLE, NodeKind::Table},
    {MD_BLOCK_THEAD, NodeKind::TableHead},
    {MD_BLOCK_TBODY, NodeKind::TableBody},
    {MD_BLOCK_TR, NodeKind::TableRow},
    {MD_BLOCK_TH, NodeKind::TableHeader},
    {MD_BLOCK_TD, NodeKind::TableCell},
};

/// @brief md4c span types that carry no payload beyond their node kind.
constexpr std::pair<MD_SPANTYPE, NodeKind> kSimpleSpans[] = {
    {MD_SPAN_EM, NodeKind::Italic},
    {MD_SPAN_STRONG, NodeKind::Bold},
    {MD_SPAN_DEL, NodeKind::Strikethrough},
    {MD_SPAN_CODE, NodeKind::InlineCode},
};

/// @brief Finds the node kind for a table-backed enum value.
template <typename EnumT, size_t N>
const NodeKind *findKind(EnumT value,
                         const std::pair<EnumT, NodeKind> (&table)[N]) {
  for (const auto &entry : table) {
    if (entry.first == value) {
      return &entry.second;
    }
  }
  return nullptr;
}

int enterBlock(MD_BLOCKTYPE type, void *detail, void *userdata) {
  auto &state = *static_cast<ParseState *>(userdata);

  switch (type) {
  case MD_BLOCK_H: {
    const auto *h = static_cast<MD_BLOCK_H_DETAIL *>(detail);
    pushNode(state, NodeKind::Heading, std::to_string(h->level));
    return 0;
  }
  case MD_BLOCK_UL:
    pushNode(state, NodeKind::List, "ul");
    return 0;
  case MD_BLOCK_OL:
    pushNode(state, NodeKind::List, "ol");
    return 0;
  case MD_BLOCK_CODE: {
    const auto *c = static_cast<MD_BLOCK_CODE_DETAIL *>(detail);
    pushNode(state, NodeKind::CodeBlock,
             c->lang.text != nullptr && c->lang.size != 0
                 ? std::string(c->lang.text, c->lang.size)
                 : std::string());
    return 0;
  }
  default:
    if (const NodeKind *kind = findKind(type, kSimpleBlocks)) {
      pushNode(state, *kind);
    }
    return 0;
  }
}

int leaveBlock(MD_BLOCKTYPE type, void * /*detail*/, void *userdata) {
  auto &state = *static_cast<ParseState *>(userdata);
  if (type != MD_BLOCK_DOC && type != MD_BLOCK_HTML) {
    state.pop();
  }
  return 0;
}

int enterSpan(MD_SPANTYPE type, void *detail, void *userdata) {
  auto &state = *static_cast<ParseState *>(userdata);

  switch (type) {
  case MD_SPAN_A: {
    const auto *a = static_cast<MD_SPAN_A_DETAIL *>(detail);
    pushNode(state, NodeKind::Link,
             a->href.text != nullptr && a->href.size != 0
                 ? std::string(a->href.text, a->href.size)
                 : std::string());
    return 0;
  }
  case MD_SPAN_IMG: {
    const auto *img = static_cast<MD_SPAN_IMG_DETAIL *>(detail);
    pushNode(state, NodeKind::Image,
             img->src.text != nullptr && img->src.size != 0
                 ? std::string(img->src.text, img->src.size)
                 : std::string());
    return 0;
  }
  default:
    if (const NodeKind *kind = findKind(type, kSimpleSpans)) {
      pushNode(state, *kind);
    }
    return 0;
  }
}

int leaveSpan(MD_SPANTYPE type, void *, void *userdata) {
  auto &state = *static_cast<ParseState *>(userdata);
  if (type == MD_SPAN_A || type == MD_SPAN_IMG ||
      findKind(type, kSimpleSpans) != nullptr) {
    state.pop();
  }
  return 0;
}

int textCallback(MD_TEXTTYPE type, const MD_CHAR *text, MD_SIZE size,
                 void *userdata) {
  auto &state = *static_cast<ParseState *>(userdata);

  switch (type) {
  case MD_TEXT_NORMAL:
    if (state.stack.back().kind == NodeKind::Image) {
      state.stack.back().text.append(text, size);
    } else {
      state.appendText(text, size);
    }
    break;
  case MD_TEXT_NULLCHAR:
    break;
  case MD_TEXT_BR: {
    Node br;
    br.kind = NodeKind::LineBreak;
    state.stack.back().children.push_back(std::move(br));
    break;
  }
  case MD_TEXT_SOFTBR:
    state.appendText("\n", 1);
    break;
  case MD_TEXT_ENTITY:
    state.appendText(text, size);
    break;
  case MD_TEXT_CODE:
    state.stack.back().text.append(text, size);
    break;
  case MD_TEXT_LATEXMATH:
    state.appendText(text, size);
    break;
  default:
    break;
  }

  return 0;
}

} // namespace

std::expected<Node, BuildError> parseMarkdown(std::string_view text) {
  ParseState state;

  MD_PARSER parser{};
  parser.flags = MD_FLAG_STRIKETHROUGH | MD_FLAG_TABLES;

  parser.enter_block = enterBlock;
  parser.leave_block = leaveBlock;
  parser.enter_span = enterSpan;
  parser.leave_span = leaveSpan;
  parser.text = textCallback;

  const int result =
      md_parse(text.data(), static_cast<MD_SIZE>(text.size()), &parser, &state);

  if (result != 0) {
    return std::unexpected(BuildError{"markdown parse failed"});
  }

  return std::move(state.stack.back());
}

} // namespace prose
} // namespace s3g
