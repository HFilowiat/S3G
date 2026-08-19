// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "prose.hpp"

#include <cstddef>
#include <expected>
#include <md4c.h>
#include <string>
#include <string_view>
#include <vector>

namespace prose {
namespace {

///@brief Accumulator state for building the AST from md4c callbacks
struct ParseState {
  std::vector<Node *> stack;
  Node root;

  ParseState() { root.kind = NodeKind::Document; }

  void push(Node node) {
    stack.back()->children.push_back(std::move(node));
    stack.push_back(&stack.back()->children.back());
  }

  void pop() { stack.pop_back(); }

  /// @brief Appends raw text to the current node as a Text child.
  void appendText(const char *text, MD_SIZE size) {
    Node textNode;
    textNode.kind = NodeKind::Text;
    textNode.text.assign(text, size);
    stack.back()->children.push_back(std::move(textNode));
  }
};

int enterBlock(MD_BLOCKTYPE type, void *detail, void *userdata) {
  auto &state = *static_cast<ParseState *>(userdata);

  switch (type) {
  case MD_BLOCK_H: {
    const auto *h = static_cast<MD_BLOCK_H_DETAIL *>(detail);
    Node node;
    node.kind = NodeKind::Heading;
    node.data = std::to_string(h->level);
    state.push(std::move(node));
    break;
  }
  case MD_BLOCK_P: {
    Node node;
    node.kind = NodeKind::Paragraph;
    state.push(std::move(node));
    break;
  }
  case MD_BLOCK_UL: {
    Node node;
    node.kind = NodeKind::List;
    node.data = "ul";
    state.push(std::move(node));
    break;
  }
  case MD_BLOCK_OL: {
    Node node;
    node.kind = NodeKind::List;
    node.data = "ol";
    state.push(std::move(node));
    break;
  }
  case MD_BLOCK_LI: {
    Node node;
    node.kind = NodeKind::ListItem;
    state.push(std::move(node));
    break;
  }
  case MD_BLOCK_CODE: {
    const auto *c = static_cast<MD_BLOCK_CODE_DETAIL *>(detail);
    Node node;
    node.kind = NodeKind::CodeBlock;
    if (c->lang.text != nullptr && c->lang.size != 0) {
      node.data.assign(c->lang.text, c->lang.size);
    }
    state.push(std::move(node));
    break;
  }
  case MD_BLOCK_QUOTE: {
    Node node;
    node.kind = NodeKind::Blockquote;
    state.push(std::move(node));
    break;
  }
  case MD_BLOCK_HR: {
    Node node;
    node.kind = NodeKind::ThematicBreak;
    state.push(std::move(node));
    break;
  }
  case MD_BLOCK_TABLE: {
    Node node;
    node.kind = NodeKind::Table;
    state.push(std::move(node));
    break;
  }
  case MD_BLOCK_THEAD: {
    Node node;
    node.kind = NodeKind::TableHead;
    state.push(std::move(node));
    break;
  }
  case MD_BLOCK_TBODY: {
    Node node;
    node.kind = NodeKind::TableBody;
    state.push(std::move(node));
    break;
  }
  case MD_BLOCK_TR: {
    Node node;
    node.kind = NodeKind::TableRow;
    state.push(std::move(node));
    break;
  }
  case MD_BLOCK_TH: {
    Node node;
    node.kind = NodeKind::TableHeader;
    state.push(std::move(node));
    break;
  }
  case MD_BLOCK_TD: {
    Node node;
    node.kind = NodeKind::TableCell;
    state.push(std::move(node));
    break;
  }

  default:
    break;
  }
  return 0;
}

int leaveBlock(MD_BLOCKTYPE, void * /*detail*/, void *userdata) {
  auto &state = *static_cast<ParseState *>(userdata);
  state.pop();
  return 0;
}

int enterSpan(MD_SPANTYPE type, void *detail, void *userdata) {
  auto &state = *static_cast<ParseState *>(userdata);

  switch (type) {
  case MD_SPAN_EM: {
    Node node;
    node.kind = NodeKind::Italic;
    state.push(std::move(node));
    break;
  }
  case MD_SPAN_STRONG: {
    Node node;
    node.kind = NodeKind::Bold;
    state.push(std::move(node));
    break;
  }
  case MD_SPAN_DEL: {
    Node node;
    node.kind = NodeKind::Strikethrough;
    state.push(std::move(node));
    break;
  }
  case MD_SPAN_CODE: {
    Node node;
    node.kind = NodeKind::InlineCode;
    state.push(std::move(node));
    break;
  }
  case MD_SPAN_A: {
    const auto *a = static_cast<MD_SPAN_A_DETAIL *>(detail);
    Node node;
    node.kind = NodeKind::Link;
    if (a->href.text != nullptr && a->href.size != 0) {
      node.data.assign(a->href.text, a->href.size);
    }
    state.push(std::move(node));
    break;
  }
  case MD_SPAN_IMG: {
    const auto *img = static_cast<MD_SPAN_IMG_DETAIL *>(detail);
    Node node;
    node.kind = NodeKind::Image;
    if (img->src.text != nullptr && img->src.size != 0) {
      node.data.assign(img->src.text, img->src.size);
    }
    state.push(std::move(node));
    break;
  }
  default:
    break;
  }
  return 0;
}

int leaveSpan(MD_SPANTYPE, void *, void *userdata) {
  auto &state = *static_cast<ParseState *>(userdata);
  state.pop();
  return 0;
}

int textCallback(MD_TEXTTYPE type, const MD_CHAR *text, MD_SIZE size,
                 void *userdata) {
  auto &state = *static_cast<ParseState *>(userdata);

  switch (type) {
  case MD_TEXT_NORMAL:
    if (state.stack.back()->kind == NodeKind::Image) {
      state.stack.back()->text.append(text, size);
    } else {
      state.appendText(text, size);
    }
    break;
  case MD_TEXT_NULLCHAR:
    break;
  case MD_TEXT_BR: {
    Node br;
    br.kind = NodeKind::LineBreak;
    state.stack.back()->children.push_back(std::move(br));
    break;
  }
  case MD_TEXT_SOFTBR:
    state.appendText("\n", 1);
    break;
  case MD_TEXT_ENTITY:
    state.appendText(text, size);
    break;
  case MD_TEXT_CODE:
    state.stack.back()->text.append(text, size);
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

std::expected<Node, std::string> parseMarkdown(std::string_view text) {
  ParseState state;
  state.stack.push_back(&state.root);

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
    return std::unexpected(std::string{"markdown parse failed"});
  }

  return std::move(state.root);
}

} // namespace prose
