// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "build_error.hpp"
#include "template.hpp"
#include <doctest/doctest.h>
#include <expected>
#include <map>
#include <string>
#include <utility>
#include <vector>

using namespace s3g;

namespace {

///@brief Compiles a set of named templates into a snippet map
///@param texts Snippet name to source text
///@return The compiled snippets, or a description of the parse error
std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>, s3g::BuildError>
compile(std::map<std::string, std::string> texts) {
  std::map<std::string, std::vector<s3g::tpl::Node>> snippets;

  for (const std::pair<const std::string, std::string> &entry : texts) {

    const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
        s3g::tpl::parseTemplate(entry.second);

    if (!parsed) {
      return std::unexpected(parsed.error());
    }

    snippets[entry.first] = *parsed;
  }
  return snippets;
}

/// @brief Parses and renders template text against a frame.
/// @param text Template source.
/// @param frame Context frame.
/// @param snippets Compiled snippets for child frames.
/// @return The rendered output, or a failure reason.
std::expected<std::string, s3g::BuildError>
renderText(const std::string &text, const s3g::tpl::Frame &frame,
           const std::map<std::string, std::vector<s3g::tpl::Node>> &snippets) {
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate(text);
  if (!parsed) {
    return std::unexpected(parsed.error());
  }
  std::string out;
  const std::expected<void, s3g::BuildError> result =
      s3g::tpl::renderTemplate(*parsed, frame, snippets, out);
  if (!result) {
    return std::unexpected(result.error());
  }
  return out;
}

/// @brief A frame with a snippet name and nothing else.
/// @param name Snippet name.
/// @return The frame.
s3g::tpl::Frame frameWith(std::string name) {
  s3g::tpl::Frame frame;
  frame.snippet = std::move(name);
  return frame;
}

} // namespace

TEST_CASE("renderTemplate records resolution events") {
  const std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>,
                      s3g::BuildError>
      snippets = compile({{"page",
                           "{{a}}{{ghost}}{{slot body}}"
                           "{{#when flag}}x{{/when}}"
                           "{{#each rows}}{{label}}{{/each}}"},
                          {"card", "<div>{{label}}</div>"}});
  REQUIRE(snippets.has_value());

  s3g::tpl::Frame frame = frameWith("page");
  frame.values["a"] = "A";
  frame.values["flag"] = ""; // falsy -> when body must not render
  s3g::tpl::Frame item;
  item.values["label"] = "R";
  frame.lists["rows"].push_back(item);
  s3g::tpl::Frame card;
  card.snippet = "card"; // unresolved label inside the slot child
  frame.slots["body"].push_back(card);

  std::vector<s3g::tpl::ResolutionEvent> events;
  std::string out;
  const std::expected<void, s3g::BuildError> result = s3g::tpl::renderTemplate(
      snippets->at("page"), frame, *snippets, out, &events);
  REQUIRE(result);
  REQUIRE(events.size() == 7);

  CHECK(events[0].kind == s3g::tpl::Node::Kind::Value);
  CHECK(events[0].name == "a");
  CHECK(events[0].resolved);
  CHECK(events[0].snippet == "page");
  CHECK(events[0].byteOffset == 0);

  CHECK(events[1].name == "ghost");
  CHECK_FALSE(events[1].resolved);
  CHECK(events[1].byteOffset == 5);

  CHECK(events[2].kind == s3g::tpl::Node::Kind::Slot);
  CHECK(events[2].name == "body");
  CHECK(events[2].resolved);
  CHECK(events[2].snippet == "page");

  CHECK(events[3].kind == s3g::tpl::Node::Kind::Value);
  CHECK(events[3].name == "label");
  CHECK_FALSE(events[3].resolved);
  CHECK(events[3].snippet == "card"); // attribution follows the child frame

  CHECK(events[4].kind == s3g::tpl::Node::Kind::When);
  CHECK(events[4].name == "flag");
  CHECK(events[4].resolved); // provided-but-falsy counts as resolved
  CHECK(events[4].snippet == "page");

  CHECK(events[5].kind == s3g::tpl::Node::Kind::Each);
  CHECK(events[5].name == "rows");
  CHECK(events[5].resolved);
  CHECK(events[5].snippet == "page");

  CHECK(events[6].name == "label");
  CHECK(events[6].resolved);
  CHECK(events[6].snippet == "page"); // loop body is page.html's own nodes

  // Falsy when produced no body events or output.
  CHECK(out.find("x") == std::string::npos);
  CHECK(out.find("R") != std::string::npos);
}

TEST_CASE("renderTemplate marks unresolved when and each") {
  const std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>,
                      s3g::BuildError>
      snippets = compile(
          {{"t", "{{#when nope}}x{{/when}}{{#each missing}}y{{/each}}"}});
  REQUIRE(snippets.has_value());

  s3g::tpl::Frame frame = frameWith("t");
  std::vector<s3g::tpl::ResolutionEvent> events;
  std::string out;
  const std::expected<void, s3g::BuildError> result =
      s3g::tpl::renderTemplate(snippets->at("t"), frame, *snippets, out,
                               &events);
  REQUIRE(result);
  REQUIRE(events.size() == 2);
  CHECK(events[0].kind == s3g::tpl::Node::Kind::When);
  CHECK_FALSE(events[0].resolved);
  CHECK(events[1].kind == s3g::tpl::Node::Kind::Each);
  CHECK_FALSE(events[1].resolved);
}

TEST_CASE("parseTemplate compiles text and value nodes") {
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate("a{{b}}c");

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->size() == 3);

  CHECK(parsed->at(0).kind == s3g::tpl::Node::Kind::Text);
  CHECK(parsed->at(0).text == "a");

  CHECK(parsed->at(1).kind == s3g::tpl::Node::Kind::Value);
  CHECK(parsed->at(1).name == "b");

  CHECK(parsed->at(2).kind == s3g::tpl::Node::Kind::Text);
  CHECK(parsed->at(2).text == "c");
}

TEST_CASE("parseTemplate trims whitespace inside braces") {
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate("{{ title }}");

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->size() == 1);

  CHECK(parsed->at(0).kind == s3g::tpl::Node::Kind::Value);
  CHECK(parsed->at(0).name == "title");
}

TEST_CASE("parseTemplate compiles slot nodes") {
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate("{{slot alpha}}{{slot beta}}");

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->size() == 2);

  CHECK(parsed->at(0).kind == s3g::tpl::Node::Kind::Slot);
  CHECK(parsed->at(0).name == "alpha");

  CHECK(parsed->at(1).kind == s3g::tpl::Node::Kind::Slot);
  CHECK(parsed->at(1).name == "beta");
}

TEST_CASE("parseTemplate trims whitespace in slot tags") {
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate("{{ slot alpha }}");

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->size() == 1);

  CHECK(parsed->at(0).kind == s3g::tpl::Node::Kind::Slot);
  CHECK(parsed->at(0).name == "alpha");
}

TEST_CASE("a token starting with slot is a value unless followed by space") {
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate("{{slotfoo}}");

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->size() == 1);

  CHECK(parsed->at(0).kind == s3g::tpl::Node::Kind::Value);
  CHECK(parsed->at(0).name == "slotfoo");
}

TEST_CASE("parseTemplate rejects malformed slot tags") {
  CHECK_FALSE(s3g::tpl::parseTemplate("{{slot}}"));
  CHECK_FALSE(s3g::tpl::parseTemplate("{{slot  }}"));
}

TEST_CASE("parseTemplate rejects unmatched block tags") {
  CHECK_FALSE(s3g::tpl::parseTemplate("{{#when key}}"));
  CHECK_FALSE(s3g::tpl::parseTemplate("{{/when}}"));
  CHECK_FALSE(s3g::tpl::parseTemplate("{{#when x}}{{#each y}}{{/when}}{{/each}}"));
  CHECK_FALSE(s3g::tpl::parseTemplate("{{#whenx}}"));
  CHECK_FALSE(s3g::tpl::parseTemplate("{{#when}}"));
  CHECK_FALSE(s3g::tpl::parseTemplate("{{/bogus}}"));
  CHECK_FALSE(s3g::tpl::parseTemplate("{{#each key}}"));
}

TEST_CASE("values render from the frame") {
  s3g::tpl::Frame frame = frameWith("main");
  frame.values["name"] = "Hello";

  const std::expected<std::string, s3g::BuildError> out =
      renderText("Hi {{name}}", frame, {});

  REQUIRE(out.has_value());

  CHECK(*out == "Hi Hello");
}

TEST_CASE("missing values render empty") {
  s3g::tpl::Frame frame = frameWith("main");
  frame.values["name"] = "Hello";

  const std::expected<std::string, s3g::BuildError> out =
      renderText("{{name}} {{missing}}", frame, {});

  REQUIRE(out.has_value());

  CHECK(*out == "Hello ");
}

TEST_CASE("values are inserted literally even when they contain {{") {
  s3g::tpl::Frame frame = frameWith("main");
  frame.values["v"] = "a{{b}}c";

  const std::expected<std::string, s3g::BuildError> out =
      renderText("{{v}}", frame, {});

  REQUIRE(out.has_value());

  CHECK(*out == "a{{b}}c");
}

TEST_CASE("when renders only for non-empty values") {
  s3g::tpl::Frame frame = frameWith("main");
  frame.values["flag"] = "yes";

  const std::expected<std::string, s3g::BuildError> first =
      renderText("{{#when flag}}on{{/when}}", frame, {});

  REQUIRE(first.has_value());

  CHECK(*first == "on");

  frame.values["flag"] = "";

  const std::expected<std::string, s3g::BuildError> second =
      renderText("{{#when flag}}on{{/when}}", frame, {});

  REQUIRE(second.has_value());

  CHECK(second->empty());

  frame.values.clear();
  const std::expected<std::string, s3g::BuildError> third =
      renderText("{{#when flag}}on{{/when}}", frame, {});

  REQUIRE(third.has_value());

  CHECK(third->empty());
}

TEST_CASE("when treats false and zero strings as falsy") {
  const char *falsyValues[] = {"", "false", "0"};

  for (const char *value : falsyValues) {
    CAPTURE(value);

    s3g::tpl::Frame frame = frameWith("main");
    frame.values["flag"] = value;

    const std::expected<std::string, s3g::BuildError> out =
        renderText("{{#when flag}}on{{/when}}", frame, {});

    REQUIRE(out.has_value());

    CHECK(out->empty());
  }

  const char *truthyValues[] = {"true", "1",  "False", "FALSE",
                                "no",   "00", "0 ",    " 0"};

  for (const char *value : truthyValues) {
    CAPTURE(value);

    s3g::tpl::Frame frame = frameWith("main");
    frame.values["flag"] = value;

    const std::expected<std::string, s3g::BuildError> out =
        renderText("{{#when flag}}on{{/when}}", frame, {});

    REQUIRE(out.has_value());

    CHECK(*out == "on");
  }
}

TEST_CASE("each iterates a list value") {
  s3g::tpl::Frame frame = frameWith("main");
  s3g::tpl::Frame first;
  first.values["name"] = "a";

  s3g::tpl::Frame second;
  second.values["name"] = "b";
  frame.lists["tags"].push_back(std::move(first));
  frame.lists["tags"].push_back(std::move(second));

  const std::expected<std::string, s3g::BuildError> out =
      renderText("{{#each tags}}<x>{{name}}</x>{{/each}}", frame, {});

  REQUIRE(out.has_value());

  CHECK(*out == "<x>a</x><x>b</x>");
}

TEST_CASE("missing each list renders nothing") {
  s3g::tpl::Frame frame = frameWith("main");

  const std::expected<std::string, s3g::BuildError> out =
      renderText("{{#each tags}}<x>{{name}}</x>{{/each}}", frame, {});

  REQUIRE(out.has_value());

  CHECK(out->empty());
}
TEST_CASE("each and when nest") {
  s3g::tpl::Frame frame = frameWith("main");
  s3g::tpl::Frame first;
  first.values["name"] = "a";
  first.values["on"] = "yes";

  s3g::tpl::Frame second;
  second.values["name"] = "b";
  frame.lists["tags"].push_back(std::move(first));
  frame.lists["tags"].push_back(std::move(second));

  const std::expected<std::string, s3g::BuildError> out = renderText(
      "{{#each tags}}{{#when on}}Y{{name}}{{/when}}{{/each}}", frame, {});

  REQUIRE(out.has_value());

  CHECK(*out == "Ya");
}
TEST_CASE("a filled slot renders child frames with their own snippets") {
  const std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>,
                      s3g::BuildError>
      snippets =
          compile({{"outer", "A{{slot items}}B"}, {"inner", "[{{text}}]"}});

  REQUIRE(snippets.has_value());

  s3g::tpl::Frame inner;
  inner.snippet = "inner";
  inner.values["text"] = "hi";

  s3g::tpl::Frame outer;
  outer.snippet = "outer";
  outer.slots["items"].push_back(std::move(inner));

  const std::expected<std::string, s3g::BuildError> out =
      renderText("A{{slot items}}B", outer, *snippets);

  REQUIRE(out.has_value());

  CHECK(*out == "A[hi]B");
}

TEST_CASE("an unfilled slot renders nothing") {
  s3g::tpl::Frame outer = frameWith("outer");
  outer.values["label"] = "unused";

  const std::expected<std::string, s3g::BuildError> out =
      renderText("A{{slot nav}}B", outer, {});

  REQUIRE(out.has_value());

  CHECK(*out == "AB");
}

TEST_CASE("an empty slot list renders nothing") {
  s3g::tpl::Frame outer = frameWith("outer");
  outer.slots["nav"];

  const std::expected<std::string, s3g::BuildError> out =
      renderText("A{{slot nav}}B", outer, {});

  REQUIRE(out.has_value());

  CHECK(*out == "AB");
}

TEST_CASE("value lookup walks up the scope chain") {
  const std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>,
                      s3g::BuildError>
      snippets = compile({{"outer", "{{site}}|{{slot items}}"},
                          {"inner", "{{site}}|{{name}}"}});

  REQUIRE(snippets.has_value());

  s3g::tpl::Frame inner;
  inner.snippet = "inner";
  inner.values["name"] = "N";

  s3g::tpl::Frame outer;
  outer.snippet = "outer";
  outer.values["site"] = "S";
  outer.slots["items"].push_back(std::move(inner));

  const std::expected<std::string, s3g::BuildError> out =
      renderText("{{site}}|{{slot items}}", outer, *snippets);

  REQUIRE(out.has_value());

  CHECK(*out == "S|S|N");
}

TEST_CASE("renderTemplate fails on unknown child snippet") {
  const std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>,
                      s3g::BuildError>
      snippets = compile({{"outer", "{{slot items}}"}});

  REQUIRE(snippets.has_value());

  s3g::tpl::Frame child;
  child.snippet = "ghost";

  s3g::tpl::Frame outer;
  outer.snippet = "outer";
  outer.slots["items"].push_back(std::move(child));

  const std::expected<std::string, s3g::BuildError> result =
      renderText("{{slot items}}", outer, *snippets);

  CHECK_FALSE(result.has_value());
  CHECK(result.error().formatted().find("unknown snippet 'ghost'") !=
        std::string::npos);
}

TEST_CASE("parseTemplate records byte offsets for tag nodes") {
  const std::string source = "x{{ #when flag }}{{ deep }}{{ /when }}y";
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate(source);

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->size() == 3);

  CHECK(parsed->at(0).byteOffset == 0);
  CHECK(parsed->at(1).kind == s3g::tpl::Node::Kind::When);
  CHECK(parsed->at(1).byteOffset == source.find("{{ #when"));
  REQUIRE(parsed->at(1).children.size() == 1);
  CHECK(parsed->at(1).children.front().kind == s3g::tpl::Node::Kind::Value);
  CHECK(parsed->at(1).children.front().byteOffset == source.find("{{ deep"));

  const std::string slots = "{{slot alpha}}{{ #each list }}{{name}}{{ /each }}";
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsedSlots =
      s3g::tpl::parseTemplate(slots);

  REQUIRE(parsedSlots.has_value());
  REQUIRE(parsedSlots->size() == 2);

  CHECK(parsedSlots->at(0).kind == s3g::tpl::Node::Kind::Slot);
  CHECK(parsedSlots->at(0).name == "alpha");
  CHECK(parsedSlots->at(0).byteOffset == slots.find("{{slot"));
  CHECK(parsedSlots->at(1).kind == s3g::tpl::Node::Kind::Each);
  CHECK(parsedSlots->at(1).byteOffset == slots.find("{{ #each"));
  REQUIRE(parsedSlots->at(1).children.size() == 1);
  CHECK(parsedSlots->at(1).children.front().kind == s3g::tpl::Node::Kind::Value);
  CHECK(parsedSlots->at(1).children.front().byteOffset ==
        slots.find("{{name}}"));
}

TEST_CASE("parseTemplate error offset converts to line/col at the boundary") {
  const std::string source = "line1\n{{#when}}";
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate(source);

  CHECK_FALSE(parsed.has_value());
  CHECK(parsed.error().message.find("requires a key") != std::string::npos);

  const auto [line, col] =
      s3g::tpl::offsetToLineCol(source, parsed.error().byteOffset);
  CHECK(line == 2);
  CHECK(col == 1);
}
