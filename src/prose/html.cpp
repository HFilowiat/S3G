// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "prose.hpp"

#include "escape.hpp"
#include <string>

namespace s3g {
namespace prose {
namespace {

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
    detail::escapeHtml(node.text, out);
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
    detail::escapeHtml(node.text, out);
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
    detail::escapeHtml(node.text, out);
    out += "</code>";
    break;

  case NodeKind::Link:
    out += "<a href=\"";
    detail::escapeHtml(node.data, out);
    out += "\">";
    for (const Node &child : node.children) {
      renderNode(child, out);
    }
    out += "</a>";
    break;

  case NodeKind::Image:
    out += "<img src=\"";
    detail::escapeHtml(node.data, out);
    out += "\" alt=\"";
    detail::escapeHtml(node.text, out);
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
} // namespace s3g
