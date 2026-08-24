// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "TestDir.hpp"
#include "prose.hpp"
#include <doctest/doctest.h>
#include <string>

// Plain text parser

TEST_CASE("parsePlainText single line") {
  const auto result = prose::parsePlainText("Hello");

  REQUIRE(result.has_value());

  const prose::Node &doc = *result;

  CHECK(doc.kind == prose::NodeKind::Document);
  REQUIRE(doc.children.size() == 1);

  CHECK(doc.children[0].kind == prose::NodeKind::Paragraph);
  REQUIRE(doc.children[0].children.size() == 1);

  CHECK(doc.children[0].children[0].kind == prose::NodeKind::Text);
  CHECK(doc.children[0].children[0].text == "Hello");
}

TEST_CASE("parsePlainText multiple lines without blank") {
  const auto result = prose::parsePlainText("a\nb");
  REQUIRE(result.has_value());

  const prose::Node &doc = *result;
  REQUIRE(doc.children.size() == 1);

  const prose::Node &para = doc.children[0];
  CHECK(para.kind == prose::NodeKind::Paragraph);

  REQUIRE(para.children.size() == 3);

  CHECK(para.children[0].kind == prose::NodeKind::Text);
  CHECK(para.children[0].text == "a");
  CHECK(para.children[1].kind == prose::NodeKind::LineBreak);
  CHECK(para.children[2].kind == prose::NodeKind::Text);
  CHECK(para.children[2].text == "b");
}

TEST_CASE("parsePlainText blank line separates paragraphs") {
  const auto result = prose::parsePlainText("a\n\nb");
  REQUIRE(result.has_value());

  const prose::Node &doc = *result;
  REQUIRE(doc.children.size() == 2);

  CHECK(doc.children[0].kind == prose::NodeKind::Paragraph);
  CHECK(doc.children[1].kind == prose::NodeKind::Paragraph);
}

TEST_CASE("parsePlainText empty input") {
  const auto result = prose::parsePlainText("");
  REQUIRE(result.has_value());

  CHECK(result->kind == prose::NodeKind::Document);
  CHECK(result->children.empty());
}

TEST_CASE("parsePlainText two-space hard break") {
  const auto result = prose::parsePlainText("a  \nb");
  REQUIRE(result.has_value());

  const prose::Node &para = result->children[0];
  REQUIRE(para.children.size() == 4);

  CHECK(para.children[0].kind == prose::NodeKind::Text);
  CHECK(para.children[0].text == "a");
  CHECK(para.children[1].kind == prose::NodeKind::LineBreak);
  CHECK(para.children[2].kind == prose::NodeKind::LineBreak);
  CHECK(para.children[3].kind == prose::NodeKind::Text);
  CHECK(para.children[3].text == "b");
}

// Markdown parser

TEST_CASE("parseMarkdown heading level 1") {
  const auto result = prose::parseMarkdown("# Hello");
  REQUIRE(result.has_value());
  REQUIRE(result->children.size() == 1);

  const prose::Node &h = result->children[0];

  CHECK(h.kind == prose::NodeKind::Heading);
  CHECK(h.data == "1");

  REQUIRE(h.children.size() == 1);
  CHECK(h.children[0].text == "Hello");
}

TEST_CASE("parseMarkdown heading level 3") {
  const auto result = prose::parseMarkdown("### Hello");
  REQUIRE(result.has_value());

  CHECK(result->children[0].kind == prose::NodeKind::Heading);
  CHECK(result->children[0].data == "3");
}

TEST_CASE("parseMarkdown paragraph") {
  const auto result = prose::parseMarkdown("Hello world");
  REQUIRE(result.has_value());
  REQUIRE(result->children.size() == 1);

  CHECK(result->children[0].kind == prose::NodeKind::Paragraph);
}

TEST_CASE("parseMarkdown bold") {
  const auto result = prose::parseMarkdown("**bold**");
  REQUIRE(result.has_value());

  const prose::Node &para = result->children[0];
  REQUIRE(para.children.size() == 1);

  CHECK(para.children[0].kind == prose::NodeKind::Bold);
  REQUIRE(para.children[0].children.size() == 1);
  CHECK(para.children[0].children[0].text == "bold");
}

TEST_CASE("parseMarkdown italic") {
  const auto result = prose::parseMarkdown("*italic*");
  REQUIRE(result.has_value());

  const prose::Node &para = result->children[0];
  REQUIRE(para.children.size() == 1);

  CHECK(para.children[0].kind == prose::NodeKind::Italic);
  REQUIRE(para.children[0].children.size() == 1);
  CHECK(para.children[0].children[0].text == "italic");
}

TEST_CASE("parseMarkdown strikethrough") {
  const auto result = prose::parseMarkdown("~~del~~");
  REQUIRE(result.has_value());

  const prose::Node &para = result->children[0];
  REQUIRE(para.children.size() == 1);

  CHECK(para.children[0].kind == prose::NodeKind::Strikethrough);
}

TEST_CASE("parseMarkdown inline code") {
  const auto result = prose::parseMarkdown("`code`");
  REQUIRE(result.has_value());

  const prose::Node &para = result->children[0];
  REQUIRE(para.children.size() == 1);

  CHECK(para.children[0].kind == prose::NodeKind::InlineCode);
  CHECK(para.children[0].text == "code");
}

TEST_CASE("parseMarkdown link") {
  const auto result = prose::parseMarkdown("[text](url)");
  REQUIRE(result.has_value());

  const prose::Node &para = result->children[0];
  REQUIRE(para.children.size() == 1);

  const prose::Node &link = para.children[0];

  CHECK(link.kind == prose::NodeKind::Link);
  CHECK(link.data == "url");
  REQUIRE(link.children.size() == 1);
  CHECK(link.children[0].text == "text");
}

TEST_CASE("parseMarkdown image") {
  const auto result = prose::parseMarkdown("![alt](src.png)");
  REQUIRE(result.has_value());

  const prose::Node &para = result->children[0];
  REQUIRE(para.children.size() == 1);

  const prose::Node &img = para.children[0];
  CHECK(img.kind == prose::NodeKind::Image);
  CHECK(img.data == "src.png");
  CHECK(img.text == "alt");
}

TEST_CASE("parseMarkdown unordered list") {
  const auto result = prose::parseMarkdown("- a\n- b");
  REQUIRE(result.has_value());
  REQUIRE(result->children.size() == 1);

  const prose::Node &list = result->children[0];
  CHECK(list.kind == prose::NodeKind::List);
  CHECK(list.data == "ul");
  REQUIRE(list.children.size() == 2);
}

TEST_CASE("parseMarkdown ordered list") {
  const auto result = prose::parseMarkdown("1. a\n2. b");
  REQUIRE(result.has_value());
  REQUIRE(result->children.size() == 1);

  const prose::Node &list = result->children[0];
  CHECK(list.kind == prose::NodeKind::List);
  CHECK(list.data == "ol");
  REQUIRE(list.children.size() == 2);
}

TEST_CASE("parseMarkdown code block with language") {
  const auto result = prose::parseMarkdown("```cpp\ncode\n```");
  REQUIRE(result.has_value());
  REQUIRE(result->children.size() == 1);
  const prose::Node &cb = result->children[0];
  CHECK(cb.kind == prose::NodeKind::CodeBlock);
  CHECK(cb.data == "cpp");
  CHECK(cb.text == "code\n");
}

TEST_CASE("parseMarkdown code block without language") {
  const auto result = prose::parseMarkdown("```\ncode\n```");
  REQUIRE(result.has_value());

  const prose::Node &cb = result->children[0];
  CHECK(cb.kind == prose::NodeKind::CodeBlock);
  CHECK(cb.data.empty());
  CHECK(cb.text == "code\n");
}

TEST_CASE("parseMarkdown blockquote") {
  const auto result = prose::parseMarkdown("> quote");
  REQUIRE(result.has_value());
  REQUIRE(result->children.size() == 1);
  CHECK(result->children[0].kind == prose::NodeKind::Blockquote);
}

TEST_CASE("parseMarkdown thematic break") {
  const auto result = prose::parseMarkdown("---");
  REQUIRE(result.has_value());
  REQUIRE(result->children.size() == 1);
  CHECK(result->children[0].kind == prose::NodeKind::ThematicBreak);
}

TEST_CASE("parseMarkdown table") {
  const auto result = prose::parseMarkdown("| A | B |\n|---|---|\n| 1 | 2 |");
  REQUIRE(result.has_value());
  REQUIRE(result->children.size() == 1);

  const prose::Node &table = result->children[0];
  CHECK(table.kind == prose::NodeKind::Table);
  REQUIRE(table.children.size() == 2);

  CHECK(table.children[0].kind == prose::NodeKind::TableHead);
  CHECK(table.children[1].kind == prose::NodeKind::TableBody);

  const prose::Node &thead = table.children[0];
  REQUIRE(thead.children.size() == 1);
  CHECK(thead.children[0].kind == prose::NodeKind::TableRow);

  const prose::Node &tbody = table.children[1];
  REQUIRE(tbody.children.size() == 1);
  CHECK(tbody.children[0].kind == prose::NodeKind::TableRow);
}

TEST_CASE("parseMarkdown empty input") {
  const auto result = prose::parseMarkdown("");
  REQUIRE(result.has_value());
  CHECK(result->kind == prose::NodeKind::Document);
  CHECK(result->children.empty());
}

// HTML renderer

TEST_CASE("renderHtml heading 1") {
  prose::Node node;
  node.kind = prose::NodeKind::Heading;
  node.data = "1";

  prose::Node child;
  child.kind = prose::NodeKind::Text;
  child.text = "Hi";

  node.children.push_back(std::move(child));
  CHECK(prose::renderHtml(node) == "<h1>Hi</h1>\n");
}

TEST_CASE("renderHtml paragraph") {
  prose::Node node;
  node.kind = prose::NodeKind::Paragraph;

  prose::Node child;
  child.kind = prose::NodeKind::Text;
  child.text = "Hi";

  node.children.push_back(std::move(child));
  CHECK(prose::renderHtml(node) == "<p>Hi</p>\n");
}

TEST_CASE("renderHtml bold") {
  prose::Node node;
  node.kind = prose::NodeKind::Bold;

  prose::Node child;
  child.kind = prose::NodeKind::Text;
  child.text = "x";

  node.children.push_back(std::move(child));
  CHECK(prose::renderHtml(node) == "<strong>x</strong>");
}

TEST_CASE("renderHtml italic") {
  prose::Node node;
  node.kind = prose::NodeKind::Italic;

  prose::Node child;
  child.kind = prose::NodeKind::Text;
  child.text = "x";

  node.children.push_back(std::move(child));
  CHECK(prose::renderHtml(node) == "<em>x</em>");
}

TEST_CASE("renderHtml strikethrough") {
  prose::Node node;
  node.kind = prose::NodeKind::Strikethrough;

  prose::Node child;
  child.kind = prose::NodeKind::Text;
  child.text = "x";

  node.children.push_back(std::move(child));
  CHECK(prose::renderHtml(node) == "<del>x</del>");
}

TEST_CASE("renderHtml inline code") {
  prose::Node node;
  node.kind = prose::NodeKind::InlineCode;
  node.text = "x";
  CHECK(prose::renderHtml(node) == "<code>x</code>");
}

TEST_CASE("renderHtml link") {
  prose::Node node;
  node.kind = prose::NodeKind::Link;
  node.data = "url";

  prose::Node child;
  child.kind = prose::NodeKind::Text;
  child.text = "text";

  node.children.push_back(std::move(child));
  CHECK(prose::renderHtml(node) == R"(<a href="url">text</a>)");
}

TEST_CASE("renderHtml image") {
  prose::Node node;
  node.kind = prose::NodeKind::Image;
  node.data = "src.png";
  node.text = "alt";
  CHECK(prose::renderHtml(node) == R"(<img src="src.png" alt="alt" />)");
}

TEST_CASE("renderHtml code block with language") {
  prose::Node node;
  node.kind = prose::NodeKind::CodeBlock;
  node.data = "c";
  node.text = "x";
  CHECK(prose::renderHtml(node) ==
        "<pre><code class=\"language-c\">x</code></pre>\n");
}

TEST_CASE("renderHtml code block without language") {
  prose::Node node;
  node.kind = prose::NodeKind::CodeBlock;
  node.text = "x";

  CHECK(prose::renderHtml(node) == "<pre><code>x</code></pre>\n");
}

TEST_CASE("renderHtml thematic break") {
  prose::Node node;
  node.kind = prose::NodeKind::ThematicBreak;
  CHECK(prose::renderHtml(node) == "<hr />\n");
}

TEST_CASE("renderHtml line break") {
  prose::Node node;
  node.kind = prose::NodeKind::LineBreak;
  CHECK(prose::renderHtml(node) == "<br />\n");
}

TEST_CASE("renderHtml escapes HTML in text") {
  prose::Node node;
  node.kind = prose::NodeKind::Text;
  node.text = "<a>&\"'";
  CHECK(prose::renderHtml(node) == "&lt;a&gt;&amp;&quot;&#39;");
}

TEST_CASE("renderHtml escapes HTML in link href") {
  prose::Node node;
  node.kind = prose::NodeKind::Link;
  node.data = "a&b";
  CHECK(prose::renderHtml(node) == R"(<a href="a&amp;b"></a>)");
}

TEST_CASE("renderHtml blockquote") {
  prose::Node node;
  node.kind = prose::NodeKind::Blockquote;

  prose::Node child;
  child.kind = prose::NodeKind::Paragraph;

  prose::Node text;
  text.kind = prose::NodeKind::Text;
  text.text = "q";

  child.children.push_back(std::move(text));
  node.children.push_back(std::move(child));
  CHECK(prose::renderHtml(node) == "<blockquote>\n<p>q</p>\n</blockquote>\n");
}

TEST_CASE("renderHtml unordered list") {
  prose::Node list;
  list.kind = prose::NodeKind::List;
  list.data = "ul";

  prose::Node li;
  li.kind = prose::NodeKind::ListItem;
  prose::Node text;

  text.kind = prose::NodeKind::Text;
  text.text = "x";
  li.children.push_back(std::move(text));
  list.children.push_back(std::move(li));
  CHECK(prose::renderHtml(list) == "<ul>\n<li>x</li>\n</ul>\n");
}

TEST_CASE("renderHtml table") {
  prose::Node table;
  table.kind = prose::NodeKind::Table;

  prose::Node row;
  row.kind = prose::NodeKind::TableRow;

  prose::Node cell;
  cell.kind = prose::NodeKind::TableCell;

  prose::Node text;
  text.kind = prose::NodeKind::Text;
  text.text = "x";

  cell.children.push_back(std::move(text));
  row.children.push_back(std::move(cell));
  table.children.push_back(std::move(row));
  CHECK(prose::renderHtml(table) ==
        "<table>\n<tr>\n<td>x</td>\n</tr>\n</table>\n");
}

// Format detection

TEST_CASE("detectFormat .md") {
  CHECK(prose::detectFormat("file.md") == prose::Format::Markdown);
}

TEST_CASE("detectFormat .markdown") {
  CHECK(prose::detectFormat("file.markdown") == prose::Format::Markdown);
}

TEST_CASE("detectFormat .txt") {
  CHECK(prose::detectFormat("file.txt") == prose::Format::PlainText);
}

TEST_CASE("detectFormat .html is unknown") {
  CHECK(prose::detectFormat("file.html") == prose::Format::Unknown);
}

TEST_CASE("detectFormat .rst is unknown") {
  CHECK(prose::detectFormat("file.rst") == prose::Format::Unknown);
}

// File handling

TEST_CASE("parseFile reads markdown file") {
  TestDir directory;
  writeTextFile(directory.file("content.md"), "# Hello");
  const auto result = prose::parseFile(directory.file("content.md"));

  REQUIRE(result.has_value());
  CHECK(result->children[0].kind == prose::NodeKind::Heading);
}

TEST_CASE("parseFile reads plain text file") {
  TestDir directory;
  writeTextFile(directory.file("content.txt"), "Hello world");
  const auto result = prose::parseFile(directory.file("content.txt"));

  REQUIRE(result.has_value());
  CHECK(result->children[0].kind == prose::NodeKind::Paragraph);
}

TEST_CASE("parseFile fails on missing file") {
  TestDir directory;
  const auto result = prose::parseFile(directory.file("missing.md"));

  CHECK_FALSE(result.has_value());
}

TEST_CASE("parseFile fails on unknown extension") {
  TestDir directory;
  writeTextFile(directory.file("file.rst"), "content");
  const auto result = prose::parseFile(directory.file("file.rst"));

  CHECK_FALSE(result.has_value());
}

// AST queries

/// @brief Concatenates all descendant text of a subtree.
std::string flatText(const prose::Node &node) {
  if (node.kind == prose::NodeKind::Text) {
    return node.text;
  }
  std::string out;
  for (const prose::Node &child : node.children) {
    out += flatText(child);
  }
  return out;
}

TEST_CASE("headings flatten levels and inline markup") {
  const auto result = prose::parseMarkdown("# Top\n\n## Sub *mixed* text\n");
  REQUIRE(result.has_value());

  std::vector<const prose::Node *> headings;
  prose::visitNodes(*result, prose::NodeKind::Heading,
                    [&](const prose::Node &node) {
                      headings.push_back(&node);
                    });

  REQUIRE(headings.size() == 2);
  CHECK(headings[0]->data == "1");
  CHECK(flatText(*headings[0]) == "Top");
  CHECK(headings[1]->data == "2");
  CHECK(flatText(*headings[1]) == "Sub mixed text");
}

TEST_CASE("images carry url and alt") {
  const auto result = prose::parseMarkdown("Intro ![logo](img/logo.png) end");
  REQUIRE(result.has_value());

  std::vector<const prose::Node *> images;
  prose::visitNodes(*result, prose::NodeKind::Image,
                    [&](const prose::Node &node) { images.push_back(&node); });

  REQUIRE(images.size() == 1);
  CHECK(images[0]->data == "img/logo.png");
  CHECK(images[0]->text == "logo");
}

TEST_CASE("code blocks carry language and code") {
  const auto result = prose::parseMarkdown("```cpp\nint x = 0;\n```");
  REQUIRE(result.has_value());

  std::vector<const prose::Node *> blocks;
  prose::visitNodes(*result, prose::NodeKind::CodeBlock,
                    [&](const prose::Node &node) { blocks.push_back(&node); });

  REQUIRE(blocks.size() == 1);
  CHECK(blocks[0]->data == "cpp");
  CHECK(blocks[0]->text == "int x = 0;\n");
}

TEST_CASE("documents without matches yield no nodes of a kind") {
  const auto result = prose::parseMarkdown("Just words.");
  REQUIRE(result.has_value());

  int visited = 0;
  prose::visitNodes(*result, prose::NodeKind::Heading,
                    [&](const prose::Node &) { ++visited; });
  prose::visitNodes(*result, prose::NodeKind::Image,
                    [&](const prose::Node &) { ++visited; });
  prose::visitNodes(*result, prose::NodeKind::CodeBlock,
                    [&](const prose::Node &) { ++visited; });
  CHECK(visited == 0);
}
