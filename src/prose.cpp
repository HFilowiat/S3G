// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "prose.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstring>
#include <expected>
#include <fstream>
#include <glaze/util/parse.hpp>
#include <iterator>
#include <md4c.h>
#include <string>
#include <string_view>
#include <vector>

// NOTE: Before adding more parsers this file should be separated, with each
// parser getting it's own file, and the lot of them moving into a subdir eg.
// ./prose

namespace prose {
namespace {
// Plain text parser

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

std::expected<Node, std::string> parsePlainText(std::string_view text) {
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

// Markdown parser (md4c)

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

// File handling

std::expected<Node, std::string> parseFile(const std::filesystem::path &path) {
  std::ifstream stream(path);
  if (!stream) {
    return std::unexpected(std::string{"can't open "} + path.string());
  }
  const std::string contents(std::istreambuf_iterator<char>(stream), {});

  const Format fmt = detectFormat(path);
  switch (fmt) {
  case Format::Markdown:
    return parseMarkdown(contents);
  case Format::PlainText:
    return parsePlainText(contents);
  default:
    return std::unexpected(std::string{"unknown format for "} + path.string());
  }
}

// HTML renderer

namespace {

void escapeHtml(const std::string &in, std::string &out) {
  for (const char c : in) {
    switch (c) {
    case '&':
      out += "&amp;";
      break;
    case '<':
      out += "&lt;";
      break;
    case '>':
      out += "&gt;";
      break;
    case '"':
      out += "&quot;";
      break;
    case '\'':
      out += "&#39;";
      break;
    default:
      out += c;
      break;
    }
  }
}

void escapeHtmlAttr(const std::string &in, std::string &out) {
  for (const char c : in) {
    switch (c) {
    case '&':
      out += "&amp;";
      break;
    case '"':
      out += "&quot;";
      break;
    case '<':
      out += "&lt;";
      break;
    case '>':
      out += "&gt;";
      break;
    default:
      out += c;
      break;
    }
  }
}

void renderNode(const Node &node, std::string &out) {
  switch (node.kind) {
    // block
  case NodeKind::Document:
    for (const Node &child : node.children) {
      renderNode(child, out);
    }
    break;

  case NodeKind::Heading:
    out += "<h" + node.data + ">";
    for (const Node &child : node.children) {
      renderNode(child, out);
    }
    out += "</h" + node.data + ">\n";
    break;

  case NodeKind::Paragraph:
    out += "<p>";
    for (const Node &child : node.children) {
      renderNode(child, out);
    }
    out += "</p>\n";
    break;

  case NodeKind::List:
    out += "<" + node.data + ">\n";
    for (const Node &child : node.children) {
      renderNode(child, out);
    }
    out += "</" + node.data + ">\n";
    break;

  case NodeKind::ListItem:
    out += "<li>";
    for (const Node &child : node.children) {
      renderNode(child, out);
    }
    out += "</li>\n";
    break;

  case NodeKind::CodeBlock:
    out += "<pre><code";
    if (!node.data.empty()) {
      out += " class=\"language-" + node.data + "\"";
    }
    out += ">";
    escapeHtml(node.text, out);
    out += "</code></pre>\n";
    break;

  case NodeKind::Blockquote:
    out += "<blockquote>\n";
    for (const Node &child : node.children) {
      renderNode(child, out);
    }
    out += "</blockquote>\n";
    break;

  case NodeKind::ThematicBreak:
    out += "<hr />\n";
    break;

  case NodeKind::Table:
    out += "<table>\n";
    for (const Node &child : node.children)
      renderNode(child, out);
    out += "</table>\n";
    break;

  case NodeKind::TableHead:
    out += "<thead>\n";
    for (const Node &child : node.children)
      renderNode(child, out);
    out += "</thead>\n";
    break;

  case NodeKind::TableBody:
    out += "<tbody>\n";
    for (const Node &child : node.children)
      renderNode(child, out);
    out += "</tbody>\n";
    break;

  case NodeKind::TableRow:
    out += "<tr>\n";
    for (const Node &child : node.children)
      renderNode(child, out);
    out += "</tr>\n";
    break;

  case NodeKind::TableHeader:
    out += "<th>";
    for (const Node &child : node.children)
      renderNode(child, out);
    out += "</th>\n";
    break;

  case NodeKind::TableCell:
    out += "<td>";
    for (const Node &child : node.children)
      renderNode(child, out);
    out += "</td>\n";
    break;

    // inline
  case NodeKind::Text:
    escapeHtml(node.text, out);
    break;

  case NodeKind::Bold:
    out += "<strong>";
    for (const Node &child : node.children) {
      renderNode(child, out);
    }
    out += "</strong>";
    break;

  case NodeKind::Italic:
    out += "<em>";
    for (const Node &child : node.children) {
      renderNode(child, out);
    }
    out += "</em>";
    break;

  case NodeKind::Strikethrough:
    out += "<del>";
    for (const Node &child : node.children) {
      renderNode(child, out);
    }
    out += "</del>";
    break;

  case NodeKind::InlineCode:
    out += "<code>";
    escapeHtml(node.text, out);
    out += "</code>";
    break;

  case NodeKind::Link:
    out += "<a href=\"";
    escapeHtmlAttr(node.data, out);
    out += "\">";
    for (const Node &child : node.children) {
      renderNode(child, out);
    }
    out += "</a>";
    break;

  case NodeKind::Image:
    out += "<img src=\"";
    escapeHtmlAttr(node.data, out);
    out += "\" alt=\"";
    escapeHtmlAttr(node.text, out);
    out += "\" />";
    break;

  case NodeKind::LineBreak:
    out += "<br />\n";
    break;
  }
}

} // namespace

std::string renderHtml(const Node &root) {
  std::string out;
  out.reserve(1024);
  renderNode(root, out);
  return out;
}

// Format detection

Format detectFormat(const std::filesystem::path &path) {
  const std::string extension = path.extension().string();

  if (extension == ".md" || extension == ".markdown") {
    return Format::Markdown;
  }
  if (extension == ".txt") {
    return Format::PlainText;
  }
  return Format::Unknown;
}

} // namespace prose
