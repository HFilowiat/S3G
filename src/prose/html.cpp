// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "prose/prose.hpp"

#include "core/escape.hpp"
#include <string>

namespace s3g {
namespace prose {
namespace {

void renderNode(const Node &node, std::string &out);

void renderWrapped(const Node &node, std::string_view open,
                   std::string_view close, bool trailingNewline,
                   std::string &out) {
  out += open;
  for (const Node &child : node.children) {
    renderNode(child, out);
  }
  out += close;
  if (trailingNewline) {
    out += '\n';
  }
}

void renderNode(const Node &node, std::string &out) {
  switch (node.kind) {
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
    renderWrapped(node, "<li>", "</li>", true, out);
    break;

  case NodeKind::CodeBlock:
    out += "<pre><code";
    if (!node.data.empty()) {
      out += " class=\"language-";
      detail::escapeHtml(node.data, out);
      out += "\"";
    }
    out += ">";
    detail::escapeHtml(node.text, out);
    out += "</code></pre>\n";
    break;

  case NodeKind::Blockquote:
    renderWrapped(node, "<blockquote>\n", "</blockquote>", true, out);
    break;

  case NodeKind::ThematicBreak:
    out += "<hr />\n";
    break;

  case NodeKind::Table:
    renderWrapped(node, "<table>\n", "</table>", true, out);
    break;

  case NodeKind::TableHead:
    renderWrapped(node, "<thead>\n", "</thead>", true, out);
    break;

  case NodeKind::TableBody:
    renderWrapped(node, "<tbody>\n", "</tbody>", true, out);
    break;

  case NodeKind::TableRow:
    renderWrapped(node, "<tr>\n", "</tr>", true, out);
    break;

  case NodeKind::TableHeader:
    renderWrapped(node, "<th>", "</th>", true, out);
    break;

  case NodeKind::TableCell:
    renderWrapped(node, "<td>", "</td>", true, out);
    break;

  case NodeKind::Text:
    detail::escapeHtml(node.text, out);
    break;

  case NodeKind::Bold:
    renderWrapped(node, "<strong>", "</strong>", false, out);
    break;

  case NodeKind::Italic:
    renderWrapped(node, "<em>", "</em>", false, out);
    break;

  case NodeKind::Strikethrough:
    renderWrapped(node, "<del>", "</del>", false, out);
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
  return Format::Unknown;
}

} // namespace prose
} // namespace s3g
