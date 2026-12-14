// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "TestDir.hpp"
#include "prose/prose.hpp"
#include <doctest/doctest.h>
#include <string>
#include <string_view>

using namespace s3g;

TEST_CASE("parseMarkdown headings carry level and text") {
  struct Case {
    std::string_view source;
    std::string_view level;
  };
  const Case cases[] = {{"# Hello", "1"}, {"### Hello", "3"}};
  for (const Case &entry : cases) {
    const auto result = s3g::prose::parseMarkdown(entry.source);
    REQUIRE(result.has_value());
    REQUIRE(result->children.size() == 1);

    const s3g::prose::Node &heading = result->children[0];
    CHECK(heading.kind == s3g::prose::NodeKind::Heading);
    CHECK(heading.data == entry.level);
    REQUIRE(heading.children.size() == 1);
    CHECK(heading.children[0].text == "Hello");
  }
}

TEST_CASE("parseMarkdown paragraph") {
  const auto result = s3g::prose::parseMarkdown("Hello world");
  REQUIRE(result.has_value());
  REQUIRE(result->children.size() == 1);

  CHECK(result->children[0].kind == s3g::prose::NodeKind::Paragraph);
}

TEST_CASE("parseMarkdown inline spans carry their text") {
  struct Case {
    std::string_view source;
    s3g::prose::NodeKind kind;
    std::string_view text;
  };
  const Case cases[] = {
      {"**bold**", s3g::prose::NodeKind::Bold, "bold"},
      {"*italic*", s3g::prose::NodeKind::Italic, "italic"},
      {"~~del~~", s3g::prose::NodeKind::Strikethrough, "del"},
  };
  for (const Case &entry : cases) {
    const auto result = s3g::prose::parseMarkdown(entry.source);
    REQUIRE(result.has_value());
    const s3g::prose::Node &para = result->children[0];
    REQUIRE(para.children.size() == 1);
    CHECK(para.children[0].kind == entry.kind);
    REQUIRE(para.children[0].children.size() == 1);
    CHECK(para.children[0].children[0].text == entry.text);
  }
}

TEST_CASE("parseMarkdown inline code") {
  const auto result = s3g::prose::parseMarkdown("`code`");
  REQUIRE(result.has_value());

  const s3g::prose::Node &para = result->children[0];
  REQUIRE(para.children.size() == 1);

  CHECK(para.children[0].kind == s3g::prose::NodeKind::InlineCode);
  CHECK(para.children[0].text == "code");
}

TEST_CASE("parseMarkdown link") {
  const auto result = s3g::prose::parseMarkdown("[text](url)");
  REQUIRE(result.has_value());

  const s3g::prose::Node &para = result->children[0];
  REQUIRE(para.children.size() == 1);

  const s3g::prose::Node &link = para.children[0];

  CHECK(link.kind == s3g::prose::NodeKind::Link);
  CHECK(link.data == "url");
  REQUIRE(link.children.size() == 1);
  CHECK(link.children[0].text == "text");
}

TEST_CASE("parseMarkdown image") {
  const auto result = s3g::prose::parseMarkdown("![alt](src.png)");
  REQUIRE(result.has_value());

  const s3g::prose::Node &para = result->children[0];
  REQUIRE(para.children.size() == 1);

  const s3g::prose::Node &img = para.children[0];
  CHECK(img.kind == s3g::prose::NodeKind::Image);
  CHECK(img.data == "src.png");
  CHECK(img.text == "alt");
}

TEST_CASE("parseMarkdown unordered list") {
  const auto result = s3g::prose::parseMarkdown("- a\n- b");
  REQUIRE(result.has_value());
  REQUIRE(result->children.size() == 1);

  const s3g::prose::Node &list = result->children[0];
  CHECK(list.kind == s3g::prose::NodeKind::List);
  CHECK(list.data == "ul");
  REQUIRE(list.children.size() == 2);
}

TEST_CASE("parseMarkdown ordered list") {
  const auto result = s3g::prose::parseMarkdown("1. a\n2. b");
  REQUIRE(result.has_value());
  REQUIRE(result->children.size() == 1);

  const s3g::prose::Node &list = result->children[0];
  CHECK(list.kind == s3g::prose::NodeKind::List);
  CHECK(list.data == "ol");
  REQUIRE(list.children.size() == 2);
}

TEST_CASE("parseMarkdown nested list") {
  const auto result = s3g::prose::parseMarkdown("- a\n  - b");
  REQUIRE(result.has_value());
  REQUIRE(result->children.size() == 1);
  REQUIRE(result->children[0].kind == s3g::prose::NodeKind::List);
  REQUIRE(result->children[0].children.size() == 1);

  const s3g::prose::Node &item = result->children[0].children[0];
  CHECK(item.kind == s3g::prose::NodeKind::ListItem);
  REQUIRE(item.children.size() == 2);
  CHECK(item.children[0].kind == s3g::prose::NodeKind::Text);
  CHECK(item.children[0].text == "a");

  const s3g::prose::Node &sub = item.children[1];
  CHECK(sub.kind == s3g::prose::NodeKind::List);
  CHECK(sub.data == "ul");
  REQUIRE(sub.children.size() == 1);
  CHECK(sub.children[0].kind == s3g::prose::NodeKind::ListItem);
  REQUIRE(sub.children[0].children.size() == 1);
  CHECK(sub.children[0].children[0].text == "b");
}

TEST_CASE("parseMarkdown code blocks carry language and code") {
  struct Case {
    std::string_view source;
    std::string_view language;
  };
  const Case cases[] = {{"```cpp\ncode\n```", "cpp"},
                        {"```\ncode\n```", ""}};
  for (const Case &entry : cases) {
    const auto result = s3g::prose::parseMarkdown(entry.source);
    REQUIRE(result.has_value());
    REQUIRE(result->children.size() == 1);
    const s3g::prose::Node &block = result->children[0];
    CHECK(block.kind == s3g::prose::NodeKind::CodeBlock);
    CHECK(block.data == entry.language);
    CHECK(block.text == "code\n");
  }
}

TEST_CASE("parseMarkdown blockquote") {
  const auto result = s3g::prose::parseMarkdown("> quote");
  REQUIRE(result.has_value());
  REQUIRE(result->children.size() == 1);
  CHECK(result->children[0].kind == s3g::prose::NodeKind::Blockquote);
}

TEST_CASE("parseMarkdown thematic break") {
  const auto result = s3g::prose::parseMarkdown("---");
  REQUIRE(result.has_value());
  REQUIRE(result->children.size() == 1);
  CHECK(result->children[0].kind == s3g::prose::NodeKind::ThematicBreak);
}

TEST_CASE("parseMarkdown table") {
  const auto result =
      s3g::prose::parseMarkdown("| A | B |\n|---|---|\n| 1 | 2 |");
  REQUIRE(result.has_value());
  REQUIRE(result->children.size() == 1);

  const s3g::prose::Node &table = result->children[0];
  CHECK(table.kind == s3g::prose::NodeKind::Table);
  REQUIRE(table.children.size() == 2);

  CHECK(table.children[0].kind == s3g::prose::NodeKind::TableHead);
  CHECK(table.children[1].kind == s3g::prose::NodeKind::TableBody);

  const s3g::prose::Node &thead = table.children[0];
  REQUIRE(thead.children.size() == 1);
  CHECK(thead.children[0].kind == s3g::prose::NodeKind::TableRow);

  const s3g::prose::Node &tbody = table.children[1];
  REQUIRE(tbody.children.size() == 1);
  CHECK(tbody.children[0].kind == s3g::prose::NodeKind::TableRow);
}

TEST_CASE("parseMarkdown empty input") {
  const auto result = s3g::prose::parseMarkdown("");
  REQUIRE(result.has_value());
  CHECK(result->kind == s3g::prose::NodeKind::Document);
  CHECK(result->children.empty());
}

TEST_CASE("renderHtml heading 1") {
  s3g::prose::Node node;
  node.kind = s3g::prose::NodeKind::Heading;
  node.data = "1";

  s3g::prose::Node child;
  child.kind = s3g::prose::NodeKind::Text;
  child.text = "Hi";

  node.children.push_back(std::move(child));
  CHECK(s3g::prose::renderHtml(node) == "<h1>Hi</h1>\n");
}

TEST_CASE("renderHtml paragraph") {
  s3g::prose::Node node;
  node.kind = s3g::prose::NodeKind::Paragraph;

  s3g::prose::Node child;
  child.kind = s3g::prose::NodeKind::Text;
  child.text = "Hi";

  node.children.push_back(std::move(child));
  CHECK(s3g::prose::renderHtml(node) == "<p>Hi</p>\n");
}

TEST_CASE("renderHtml wraps inline text nodes") {
  struct Case {
    s3g::prose::NodeKind kind;
    std::string_view expected;
  };
  const Case cases[] = {
      {s3g::prose::NodeKind::Bold, "<strong>x</strong>"},
      {s3g::prose::NodeKind::Italic, "<em>x</em>"},
      {s3g::prose::NodeKind::Strikethrough, "<del>x</del>"},
  };
  for (const Case &entry : cases) {
    s3g::prose::Node node;
    node.kind = entry.kind;

    s3g::prose::Node child;
    child.kind = s3g::prose::NodeKind::Text;
    child.text = "x";

    node.children.push_back(std::move(child));
    CHECK(s3g::prose::renderHtml(node) == entry.expected);
  }
}

TEST_CASE("renderHtml inline code") {
  s3g::prose::Node node;
  node.kind = s3g::prose::NodeKind::InlineCode;
  node.text = "x";
  CHECK(s3g::prose::renderHtml(node) == "<code>x</code>");
}

TEST_CASE("renderHtml link") {
  s3g::prose::Node node;
  node.kind = s3g::prose::NodeKind::Link;
  node.data = "url";

  s3g::prose::Node child;
  child.kind = s3g::prose::NodeKind::Text;
  child.text = "text";

  node.children.push_back(std::move(child));
  CHECK(s3g::prose::renderHtml(node) == R"(<a href="url">text</a>)");
}

TEST_CASE("renderHtml image") {
  s3g::prose::Node node;
  node.kind = s3g::prose::NodeKind::Image;
  node.data = "src.png";
  node.text = "alt";
  CHECK(s3g::prose::renderHtml(node) == R"(<img src="src.png" alt="alt" />)");
}

TEST_CASE("renderHtml code blocks carry language and escape it") {
  struct Case {
    std::string data;
    std::string_view expected;
  };
  const Case cases[] = {
      {"c", "<pre><code class=\"language-c\">x</code></pre>\n"},
      {"", "<pre><code>x</code></pre>\n"},
      {"\"><script>",
       "<pre><code class=\"language-&quot;&gt;&lt;script&gt;\">x</code></pre>\n"},
  };
  for (const Case &entry : cases) {
    s3g::prose::Node node;
    node.kind = s3g::prose::NodeKind::CodeBlock;
    node.data = entry.data;
    node.text = "x";
    CHECK(s3g::prose::renderHtml(node) == entry.expected);
  }
}

TEST_CASE("renderHtml renders void elements") {
  struct Case {
    s3g::prose::NodeKind kind;
    std::string_view expected;
  };
  const Case cases[] = {
      {s3g::prose::NodeKind::ThematicBreak, "<hr />\n"},
      {s3g::prose::NodeKind::LineBreak, "<br />\n"},
  };
  for (const Case &entry : cases) {
    s3g::prose::Node node;
    node.kind = entry.kind;
    CHECK(s3g::prose::renderHtml(node) == entry.expected);
  }
}

TEST_CASE("renderHtml escapes HTML in text") {
  s3g::prose::Node node;
  node.kind = s3g::prose::NodeKind::Text;
  node.text = "<a>&\"'";
  CHECK(s3g::prose::renderHtml(node) == "&lt;a&gt;&amp;&quot;&#39;");
}

TEST_CASE("renderHtml escapes HTML in link href") {
  s3g::prose::Node node;
  node.kind = s3g::prose::NodeKind::Link;
  node.data = "a&b";
  CHECK(s3g::prose::renderHtml(node) == R"(<a href="a&amp;b"></a>)");
}

TEST_CASE("renderHtml blockquote") {
  s3g::prose::Node node;
  node.kind = s3g::prose::NodeKind::Blockquote;

  s3g::prose::Node child;
  child.kind = s3g::prose::NodeKind::Paragraph;

  s3g::prose::Node text;
  text.kind = s3g::prose::NodeKind::Text;
  text.text = "q";

  child.children.push_back(std::move(text));
  node.children.push_back(std::move(child));
  CHECK(s3g::prose::renderHtml(node) ==
        "<blockquote>\n<p>q</p>\n</blockquote>\n");
}

TEST_CASE("renderHtml unordered list") {
  s3g::prose::Node list;
  list.kind = s3g::prose::NodeKind::List;
  list.data = "ul";

  s3g::prose::Node li;
  li.kind = s3g::prose::NodeKind::ListItem;
  s3g::prose::Node text;

  text.kind = s3g::prose::NodeKind::Text;
  text.text = "x";
  li.children.push_back(std::move(text));
  list.children.push_back(std::move(li));
  CHECK(s3g::prose::renderHtml(list) == "<ul>\n<li>x</li>\n</ul>\n");
}

TEST_CASE("renderHtml table") {
  s3g::prose::Node table;
  table.kind = s3g::prose::NodeKind::Table;

  s3g::prose::Node row;
  row.kind = s3g::prose::NodeKind::TableRow;

  s3g::prose::Node cell;
  cell.kind = s3g::prose::NodeKind::TableCell;

  s3g::prose::Node text;
  text.kind = s3g::prose::NodeKind::Text;
  text.text = "x";

  cell.children.push_back(std::move(text));
  row.children.push_back(std::move(cell));
  table.children.push_back(std::move(row));
  CHECK(s3g::prose::renderHtml(table) ==
        "<table>\n<tr>\n<td>x</td>\n</tr>\n</table>\n");
}

TEST_CASE("detectFormat maps known and unknown extensions") {
  struct Case {
    std::string_view path;
    s3g::prose::Format expected;
  };
  const Case cases[] = {
      {"file.md", s3g::prose::Format::Markdown},
      {"file.markdown", s3g::prose::Format::Markdown},
      {"file.html", s3g::prose::Format::Unknown},
      {"file.rst", s3g::prose::Format::Unknown},
  };
  for (const Case &entry : cases) {
    CHECK(s3g::prose::detectFormat(entry.path) == entry.expected);
  }
}

TEST_CASE("parseFile reads markdown file") {
  TestDir directory;
  writeTextFile(directory.file("content.md"), "# Hello");
  const auto result = s3g::prose::parseFile(directory.file("content.md"));

  REQUIRE(result.has_value());
  CHECK(result->children[0].kind == s3g::prose::NodeKind::Heading);
}

TEST_CASE("parseFile fails on missing file") {
  TestDir directory;
  const auto result = s3g::prose::parseFile(directory.file("missing.md"));

  CHECK_FALSE(result.has_value());
}

TEST_CASE("parseFile fails on unknown extension") {
  TestDir directory;
  writeTextFile(directory.file("file.rst"), "content");
  const auto result = s3g::prose::parseFile(directory.file("file.rst"));

  CHECK_FALSE(result.has_value());
}

std::string flatText(const s3g::prose::Node &node) {
  if (node.kind == s3g::prose::NodeKind::Text) {
    return node.text;
  }
  std::string out;
  for (const s3g::prose::Node &child : node.children) {
    out += flatText(child);
  }
  return out;
}

TEST_CASE("headings flatten levels and inline markup") {
  const auto result =
      s3g::prose::parseMarkdown("# Top\n\n## Sub *mixed* text\n");
  REQUIRE(result.has_value());

  std::vector<const s3g::prose::Node *> headings;
  s3g::prose::visitNodes(
      *result, s3g::prose::NodeKind::Heading,
      [&](const s3g::prose::Node &node) { headings.push_back(&node); });

  REQUIRE(headings.size() == 2);
  CHECK(headings[0]->data == "1");
  CHECK(flatText(*headings[0]) == "Top");
  CHECK(headings[1]->data == "2");
  CHECK(flatText(*headings[1]) == "Sub mixed text");
}

TEST_CASE("images carry url and alt") {
  const auto result =
      s3g::prose::parseMarkdown("Intro ![logo](img/logo.png) end");
  REQUIRE(result.has_value());

  std::vector<const s3g::prose::Node *> images;
  s3g::prose::visitNodes(
      *result, s3g::prose::NodeKind::Image,
      [&](const s3g::prose::Node &node) { images.push_back(&node); });

  REQUIRE(images.size() == 1);
  CHECK(images[0]->data == "img/logo.png");
  CHECK(images[0]->text == "logo");
}

TEST_CASE("code blocks carry language and code") {
  const auto result = s3g::prose::parseMarkdown("```cpp\nint x = 0;\n```");
  REQUIRE(result.has_value());

  std::vector<const s3g::prose::Node *> blocks;
  s3g::prose::visitNodes(
      *result, s3g::prose::NodeKind::CodeBlock,
      [&](const s3g::prose::Node &node) { blocks.push_back(&node); });

  REQUIRE(blocks.size() == 1);
  CHECK(blocks[0]->data == "cpp");
  CHECK(blocks[0]->text == "int x = 0;\n");
}

TEST_CASE("documents without matches yield no nodes of a kind") {
  const auto result = s3g::prose::parseMarkdown("Just words.");
  REQUIRE(result.has_value());

  int visited = 0;
  s3g::prose::visitNodes(*result, s3g::prose::NodeKind::Heading,
                         [&](const s3g::prose::Node &) { ++visited; });
  s3g::prose::visitNodes(*result, s3g::prose::NodeKind::Image,
                         [&](const s3g::prose::Node &) { ++visited; });
  s3g::prose::visitNodes(*result, s3g::prose::NodeKind::CodeBlock,
                         [&](const s3g::prose::Node &) { ++visited; });
  CHECK(visited == 0);
}

TEST_CASE("visitNodes finds nested nodes of a kind") {
  const auto result = s3g::prose::parseMarkdown("- a\n  - b");
  REQUIRE(result.has_value());

  std::vector<const s3g::prose::Node *> lists;
  s3g::prose::visitNodes(
      *result, s3g::prose::NodeKind::List,
      [&](const s3g::prose::Node &node) { lists.push_back(&node); });

  REQUIRE(lists.size() == 2);
  CHECK(lists[0]->data == "ul");
  CHECK(lists[1]->data == "ul");
}
